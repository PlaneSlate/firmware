#pragma once
#include "planeslate/services.hpp"
#include <cstdio>
#include <picosha2.h>
#include "planeslate/transfer_profile.hpp"

namespace planeslate {
// USB package records override the manual manifest; original SD packs remain intact.
Blob installed_manifest(Files&, const std::string& kind);
// Resolve an immutable image reference in the active library's bounded on-disk table.
std::string installed_livery_path(Files&, const std::string&, const std::string&, std::size_t);
class SdTransfer {
public:
    explicit SdTransfer(std::string root,bool stage_only=false): root_(std::move(root)),stage_only_(stage_only) {}
    ~SdTransfer() { abort(); }
    std::string command(const std::string&, Millis now, bool mounted);
    bool write_binary(const char* data, std::size_t size, Millis now, bool mounted);
    const std::string& binary_error() const { return binary_error_; }
    void tick(Millis now, bool mounted);
    bool active() const { return active_; }
    void abort();
    // Both verified components become visible through one AtomicStore commit.
    bool activate_content(SdTransfer& catalog,const std::string& version,unsigned sequence,const std::string& airport_variant={});
    bool staged() const { return !staged_record_.empty(); }
    const TransferProfile& profile() const { return profile_; }
    void progress(TransferProgressSink sink){progress_=std::move(sink);}
private:
    TransferProgressSink progress_;
    TransferProfile profile_;
    std::string root_, kind_, version_, prefix_, target_, temporary_, expected_hash_, plan_hash_, manifest_hash_;
    // One bounded previous parent path, valid only within the current transfer.
    std::string checked_parent_;
    std::string reuse_prefix_;
    std::string reuse_last_, reuse_temporary_;
    std::FILE* reuse_output_ = nullptr;
    picosha2::hash256_one_by_one reuse_hash_;
    unsigned reused_files_ = 0;
    std::unique_ptr<Reader> reuse_input_;
    unsigned reuse_input_files_ = 0;
    std::FILE* output_ = nullptr;
    picosha2::hash256_one_by_one plan_;
    std::size_t bytes_=0, offset_=0;
    unsigned expected_files_=0, files_=0;
    Millis touched_=0;
    bool active_=false;
    bool stage_only_=false;
    std::string staged_record_;
    std::string binary_error_;
    bool complete_file();
};
}
