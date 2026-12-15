#pragma once
#include "planeslate/services.hpp"
#include <picosha2.h>
namespace planeslate {
inline constexpr const char* firmware_repository="https://github.com/PlaneSlate/firmware/releases/download/";
struct FirmwareRelease {
    std::string product,version,url,checksum;
    unsigned sequence=0;
    std::size_t bytes=0;
    unsigned hardware_revision=0;
    std::string notes_de={},notes_en={};
    bool has_notes() const { return !notes_de.empty()&&!notes_en.empty(); }
};
inline constexpr unsigned firmware_check_interval=7*24*60*60;
inline bool firmware_check_due(unsigned now,unsigned last){
    return now>=1704067200u&&(!last||now<last||now-last>=firmware_check_interval);
}
bool firmware_manifest(const std::string&,const std::string& product,unsigned minimum_sequence,
                       std::size_t capacity,FirmwareRelease&,unsigned hardware_revision=0);
std::string firmware_marker(const FirmwareRelease&);
// Match the executable cache address range supported by the compiled SDK.
// Subtraction avoids accepting wrapped address + length arithmetic.
inline bool firmware_partition_fits_mapping(std::size_t address,std::size_t bytes,std::size_t limit){
    return bytes&&address<limit&&bytes<=limit-address;
}
enum class FirmwareError { none, state, length, target_begin, target_write, stream_hash, sdk_end, partition_read, marker, readback_hash, boot_selection, target_verify };
const char* firmware_error_name(FirmwareError);
class FirmwareTarget {
public:
    virtual ~FirmwareTarget()=default;
    virtual bool begin(std::size_t)=0;
    virtual bool write(const char*,std::size_t)=0;
    // Seal and reread the inactive partition, checking hash AND compiled identity.
    virtual bool verify(const FirmwareRelease&)=0;
    virtual bool activate()=0;
    virtual void abort()=0;
    virtual FirmwareError error()const{return FirmwareError::target_verify;}
    virtual int sdk_error()const{return 0;}
};
class FirmwareUpdate {
public:
    FirmwareUpdate(FirmwareTarget& target,FirmwareRelease release):target_(target),release_(std::move(release)){}
    ~FirmwareUpdate(){if(started_&&!committed_)target_.abort();}
    bool begin();
    bool write(const char*,std::size_t);
    bool verify(); // Seal/check only; never select a boot partition.
    bool finish();
    std::size_t received()const{return received_;}
    FirmwareError error()const{return error_;}
    const std::string& computed_checksum()const{return checksum_;}
private:
    FirmwareTarget& target_;FirmwareRelease release_;
    picosha2::hash256_one_by_one hash_;
    std::size_t received_=0;
    bool started_=false,failed_=false,committed_=false;
    FirmwareError error_=FirmwareError::none;
    bool verified_=false;
    std::string checksum_;
};
}
