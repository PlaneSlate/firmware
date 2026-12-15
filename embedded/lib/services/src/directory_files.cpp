#include "planeslate/directory_files.hpp"
#include <array>
#include <cerrno>
#include <cstdio>
#include <dirent.h>
#include <fcntl.h>
#include <limits>
#include <picosha2.h>
#if defined(PLANESLATE_MICRO)
#include <esp_heap_caps.h>
#include <mbedtls/sha256.h>
#endif
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace planeslate {
namespace {
#if defined(ARDUINO_ARCH_ESP32)
// POSIX descriptors avoid newlib FILE's lazy recursive-lock allocation. That
// allocation aborts instead of returning ENOMEM under internal heap pressure.
class FileReader final : public Reader {
    int file_;
public:
    explicit FileReader(int file):file_(file){}
    ~FileReader() override {::close(file_);}
    bool seek(std::size_t offset) override {return offset<=static_cast<std::size_t>(std::numeric_limits<off_t>::max())&&::lseek(file_,static_cast<off_t>(offset),SEEK_SET)>=0;}
    int read(char* destination,std::size_t capacity) override {return static_cast<int>(::read(file_,destination,capacity));}
};
#else
class FileReader final : public Reader {
    std::FILE* file_;
public:
    explicit FileReader(std::FILE* file) : file_(file) {}
    ~FileReader() override { std::fclose(file_); }
    bool seek(std::size_t offset) override { return std::fseek(file_, static_cast<long>(offset), SEEK_SET) == 0; }
    int read(char* destination, std::size_t capacity) override {
        auto count = std::fread(destination, 1, capacity, file_);
        return std::ferror(file_) ? -1 : static_cast<int>(count);
    }
};
#endif
}
bool verify_file_sha256(Files& files, const std::string& path, std::size_t bytes,
                        const std::string& digest, std::string* error) {
    auto fail = [&](const std::string& reason) {
        if (error) *error = reason;
        return false;
    };
    auto input = files.open(path);
    if (!input) return fail("open errno=" + std::to_string(errno));

#if defined(PLANESLATE_MICRO)
    // A staged catalog can be tens of megabytes. Use the Micro's accelerated
    // SHA-256 and larger reads so this check does not stall the download.
    constexpr std::size_t batch = 32768;
    std::unique_ptr<char, decltype(&heap_caps_free)> large(
        bytes >= batch ? static_cast<char*>(heap_caps_malloc(batch, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)) : nullptr,
        heap_caps_free);
    std::array<char, 1024> fallback{};
    char* buffer = large ? large.get() : fallback.data();
    const auto capacity = large ? batch : fallback.size();
    mbedtls_sha256_context hash;
    mbedtls_sha256_init(&hash);
    const std::unique_ptr<mbedtls_sha256_context, decltype(&mbedtls_sha256_free)> cleanup(&hash, mbedtls_sha256_free);
    if (mbedtls_sha256_starts(&hash, 0) != 0) return fail("sha256 setup failed");
#else
    std::array<char, 4096> local{};
    char* buffer = local.data();
    const auto capacity = local.size();
    picosha2::hash256_one_by_one hash;
#endif
    std::size_t total = 0;
    for (;;) {
        const auto count = input->read(buffer, capacity);
        if (count < 0) return fail("read errno=" + std::to_string(errno));
        if (!count) break;
        if (static_cast<std::size_t>(count) > bytes - total) return fail("file too large");
        total += count;
#if defined(PLANESLATE_MICRO)
        if (mbedtls_sha256_update(&hash, reinterpret_cast<const unsigned char*>(buffer), count) != 0)
            return fail("sha256 update failed");
#else
        hash.process(buffer, buffer + count);
#endif
    }
    if (total != bytes) return fail("length " + std::to_string(total) + "/" + std::to_string(bytes));
#if defined(PLANESLATE_MICRO)
    std::array<unsigned char, 32> actual{};
    if (mbedtls_sha256_finish(&hash, actual.data()) != 0) return fail("sha256 finish failed");
    const auto checksum = picosha2::bytes_to_hex_string(actual.begin(), actual.end());
#else
    hash.finish();
    const auto checksum = picosha2::get_hash_hex_string(hash);
#endif
    if (checksum != digest) return fail("sha256 differs");
    return true;
}
std::unique_ptr<Reader> DirectoryFiles::open(const std::string& path) {
    if (!safe_relative_path(path)) return {};
#if defined(ARDUINO_ARCH_ESP32)
    const int file=::open((root_+"/"+path).c_str(),O_RDONLY);
    return file>=0?std::make_unique<FileReader>(file):nullptr;
#else
    auto* file = std::fopen((root_ + "/" + path).c_str(), "rb");
    return file ? std::make_unique<FileReader>(file) : nullptr;
#endif
}
Blob DirectoryFiles::read(const std::string& path, std::size_t limit) {
    if (!safe_relative_path(path)) return {ReadStatus::error, {}};
    errno = 0;
    auto input = open(path);
    if (!input) return {errno == ENOENT ? ReadStatus::missing : ReadStatus::error, {}};
    Blob result{ReadStatus::ok, {}};
    // This runs inside nested catalog/livery lookups on the SD worker stack.
    std::array<char, 1024> buffer{};
    for (;;) {
        auto n = input->read(buffer.data(), buffer.size());
        if (n < 0 || (n > 0 && result.data.size() + static_cast<unsigned>(n) > limit)) return {ReadStatus::error, {}};
        if (!n) return result;
        result.data.append(buffer.data(), n);
    }
}
bool DirectoryFiles::write_sync(const std::string& path, const std::string& data) {
    // Mutable records live directly in the storage root; library generations are immutable.
    if (!safe_relative_path(path) || path.find('/') != std::string::npos) return false;
#if defined(ARDUINO_ARCH_ESP32)
    const int file=::open((root_+"/"+path).c_str(),O_WRONLY|O_CREAT|O_TRUNC,0666);
    if(file<0)return false;
    std::size_t written=0;
    while(written<data.size()){
        const auto count=::write(file,data.data()+written,data.size()-written);
        if(count<0&&errno==EINTR)continue;
        if(count<=0){::close(file);return false;}
        written+=static_cast<std::size_t>(count);
    }
    const bool synced=::fsync(file)==0;
    const bool closed=::close(file)==0;
    return synced&&closed;
#else
    auto* file = std::fopen((root_ + "/" + path).c_str(), "wb");
    if (!file) return false;
    bool ok = std::fwrite(data.data(), 1, data.size(), file) == data.size() && std::fflush(file) == 0;
#ifdef _WIN32
    if (ok) ok = _commit(_fileno(file)) == 0;
#else
    if (ok) ok = fsync(fileno(file)) == 0;
#endif
    return std::fclose(file) == 0 && ok;
#endif
}
bool DirectoryFiles::remove(const std::string& path) {
    if (!safe_relative_path(path) || path.find('/') != std::string::npos) return false;
    errno = 0;
    return std::remove((root_ + "/" + path).c_str()) == 0 || errno == ENOENT;
}
bool DirectoryFiles::list(std::vector<std::string>& out) {
    auto* directory = opendir(root_.c_str());
    if (!directory) return false;
    out.clear(); errno = 0;
    while (auto* entry = readdir(directory)) {
        std::string name = entry->d_name;
        if (name != "." && name != "..") out.push_back(std::move(name));
        errno = 0;
    }
    bool ok = errno == 0;
    return closedir(directory) == 0 && ok;
}
} // namespace planeslate
