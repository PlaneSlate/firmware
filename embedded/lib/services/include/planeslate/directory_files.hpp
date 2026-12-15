#pragma once
#include "planeslate/services.hpp"

namespace planeslate {
bool verify_file_sha256(Files&, const std::string& path, std::size_t bytes,
                        const std::string& digest, std::string* error = nullptr);

// Works with an already-mounted ESP VFS directory and with desktop test folders.
// Does not format a card, mount hardware, create directories, or follow URLs.
class DirectoryFiles final : public Files {
public:
    explicit DirectoryFiles(std::string root,CatalogVerificationCache* verification=nullptr) : root_(std::move(root)),verification_(verification) {}
    CatalogVerificationCache* catalog_verification_cache() override { return verification_; }
    Blob read(const std::string&, std::size_t limit) override;
    std::unique_ptr<Reader> open(const std::string&) override;
    bool write_sync(const std::string&, const std::string&) override;
    bool remove(const std::string&) override;
    bool list(std::vector<std::string>&) override;
private:
    std::string root_;
    CatalogVerificationCache* verification_;
};
} // namespace planeslate
