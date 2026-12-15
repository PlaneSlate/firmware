#pragma once
#include <ArduinoJson.h>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <string>
#include <optional>
#include <limits>
#if defined(ARDUINO_ARCH_ESP32)
#include <esp_heap_caps.h>
#endif

namespace planeslate::detail {
// A malformed document cannot exhaust the firmware heap through JSON nodes.
class BudgetAllocator : public ArduinoJson::Allocator {
    struct alignas(std::max_align_t) Header { std::size_t size; };
    std::size_t used_ = 0, limit_;
    bool external_;
public:
    explicit BudgetAllocator(std::size_t limit = 768 * 1024,bool external = true) : limit_(limit),external_(external) {}
    void* allocate(std::size_t size) override {
        if (size > limit_ - used_ || size > std::numeric_limits<std::size_t>::max()-sizeof(Header)) return nullptr;
        void* allocation;
#if defined(ARDUINO_ARCH_ESP32)
        allocation=external_?heap_caps_malloc(sizeof(Header)+size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT):std::malloc(sizeof(Header)+size);
#else
        (void)external_;allocation=std::malloc(sizeof(Header)+size);
#endif
        auto* header = static_cast<Header*>(allocation);
        if (!header) return nullptr;
        header->size = size; used_ += size;
        return header + 1;
    }
    void deallocate(void* ptr) override {
        if (!ptr) return;
        auto* header = static_cast<Header*>(ptr) - 1;
        used_ -= header->size; std::free(header);
    }
    void* reallocate(void* ptr, std::size_t size) override {
        if (!ptr) return allocate(size);
        auto* old = static_cast<Header*>(ptr) - 1;
        const auto previous = old->size;
        if (size > limit_ - used_ + previous || size > std::numeric_limits<std::size_t>::max()-sizeof(Header)) return nullptr;
        void* allocation;
#if defined(ARDUINO_ARCH_ESP32)
        allocation=external_?heap_caps_realloc(old,sizeof(Header)+size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT):std::realloc(old,sizeof(Header)+size);
#else
        allocation=std::realloc(old,sizeof(Header)+size);
#endif
        auto* header = static_cast<Header*>(allocation);
        // String parsers may rely on shrinking never failing. realloc failure
        // leaves the old block intact: retain its real budget instead of
        // returning null for a request it already has enough space to satisfy.
        if (!header) return size <= previous ? ptr : nullptr;
        header->size = size; used_ = used_ - previous + size;
        return header + 1;
    }
};
template<typename... Options>
inline bool parse(JsonDocument& doc, const std::string& text, Options... options) {
    struct Input {
        const std::string& text;
        std::size_t offset = 0;
        int read() { return offset < text.size() ? static_cast<unsigned char>(text[offset++]) : -1; }
        std::size_t readBytes(char* out, std::size_t count) {
            auto size = std::min(count, text.size() - offset);
            std::memcpy(out, text.data() + offset, size); offset += size; return size;
        }
    } input{text};
    if (deserializeJson(doc, input, DeserializationOption::NestingLimit(8), options...) || doc.overflowed()) return false;
    for (; input.offset < text.size(); ++input.offset) if (text[input.offset] != ' ' && text[input.offset] != '\r' && text[input.offset] != '\n' && text[input.offset] != '\t') return false;
    return true;
}
inline std::string text(JsonVariantConst value, std::size_t maximum = 32) {
    if (!value.is<const char*>()) return {};
    std::string result = value.as<std::string>();
    if (result.size() > maximum) return {};
    const auto start = result.find_first_not_of(" \r\n\t");
    if (start == std::string::npos) return {};
    result = result.substr(start, result.find_last_not_of(" \r\n\t") - start + 1);
    for (char& c : result) if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
    return result;
}
inline bool code(const std::string& value, std::size_t minimum, std::size_t maximum) {
    if (value.size() < minimum || value.size() > maximum) return false;
    for (char c : value) if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return false;
    return true;
}
inline std::optional<double> number(JsonVariantConst value) {
    if (value.isNull() || value.is<bool>()) return {};
    double result;
    if (value.is<const char*>()) {
        const char* input = value.as<const char*>();
        if (!*input) return {};
        char* end = nullptr;
        result = std::strtod(input, &end);
        if (end == input || *end) return {};
    } else if (value.is<double>()) result = value.as<double>();
    else return {};
    return std::isfinite(result) ? std::optional<double>(result) : std::nullopt;
}
inline std::string serialize(const JsonDocument& doc) {
    std::string result;
    if (!doc.overflowed()) serializeJson(doc, result);
    return result;
}
} // namespace planeslate::detail
