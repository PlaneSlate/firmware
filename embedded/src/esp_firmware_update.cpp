#include "esp_firmware_update.hpp"
#include "esp_release_stream.hpp"
#include "planeslate/firmware_identity.hpp"
#include "product.hpp"
#include "planeslate/firmware_update.hpp"
#include "planeslate/json_helpers.hpp"
#include <esp_ota_ops.h>
#include <WiFi.h>
#include <ctime>
#include <mutex>
#include <array>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_image_format.h>
#include <esp_chip_info.h>

#if (defined(PLANESLATE_MINI_P4_V13) || defined(PLANESLATE_PLUS_P4_V13)) && !CONFIG_ESP32P4_SELECTS_REV_LESS_V3
#error P4 revision 1.3 requires a Pre-v3 SDK
#endif

// Arduino's default confirms before setup(). Defer to PlaneSlate's startup health gate.
extern "C" bool verifyRollbackLater(){return true;}
namespace planeslate::esp {
namespace {
std::mutex mutex;
std::string pending,state="idle",message="Check for updates to begin.";
FirmwareRelease release;
bool running=false,boot_healthy=false;
bool installing=false;Millis finished_at=0;
Millis health_start=0;
std::size_t received=0;
std::string error_code="none";
int sdk_error=0;
unsigned verify_free_before=0,verify_free_after_tls=0;
struct InactiveCheck {int with_tls=-1,without_tls=-1;unsigned bytes=0;bool tls_open=false;} inactive_check;
std::string diagnostic_version,diagnostic_hash,diagnostic_expected;
unsigned checked_at=0,next_attempt=0,dismissed=0;
bool schedule_loaded=false;
#if defined(PLANESLATE_PLUS_P4_V13)
const std::string feed="https://github.com/PlaneSlate/firmware/releases/download/plus-p4-v1.3-ota/firmware-updates.json";
constexpr unsigned ota_revision=103;
constexpr const char* ota_channel="plus-p4-v1.3";
#elif defined(PLANESLATE_MINI_P4_V13)
const std::string feed="https://github.com/PlaneSlate/firmware/releases/download/mini-p4-v1.3-ota/firmware-updates.json";
constexpr unsigned ota_revision=103;
constexpr const char* ota_channel="mini-p4-v1.3";
#else
const std::string feed="https://github.com/PlaneSlate/firmware/releases/latest/download/firmware-updates.json";
constexpr unsigned ota_revision=0;
constexpr const char* ota_channel="stable";
#endif
bool ota_hardware_matches(){
    esp_chip_info_t chip{};esp_chip_info(&chip);
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
    return chip.model==CHIP_ESP32P4&&(ota_revision?chip.revision==ota_revision:chip.revision>=301&&chip.revision<=399);
#else
    return chip.model==CHIP_ESP32S3&&chip.revision<=99;
#endif
}
bool ota_partition_usable(const esp_partition_t* partition){
    if(!partition)return false;
#if !CONFIG_BOOTLOADER_CACHE_32BIT_ADDR_QUAD_FLASH && !CONFIG_BOOTLOADER_CACHE_32BIT_ADDR_OCTAL_FLASH
    return firmware_partition_fits_mapping(partition->address,partition->size,0x1000000);
#else
    return true;
#endif
}
void load_schedule(){
    if(schedule_loaded)return;
    Preferences records;
    if(records.begin("ps-firmware",false)){
        checked_at=records.getUInt("checked",0);
        dismissed=records.getUInt("dismissed",0);
        const auto* partition=esp_ota_get_next_update_partition(nullptr);
        const auto floor=std::max<unsigned>(firmware_sequence,records.getUInt("confirmed",0));
        if(state=="idle"&&ota_partition_usable(partition)&&
           firmware_manifest(records.getString("offer").c_str(),product.id,floor,partition->size,release,ota_revision)){
            state="available";message="Firmware update available.";
        }
        records.end();schedule_loaded=true;
    }
}
void save_check_result(){
    Preferences records;
    if(!records.begin("ps-firmware",false))return;
    bool saved=true;
    if(state=="available"&&release.has_notes()){
        JsonDocument doc;
        doc["schema"]=1;doc["format"]="planeslate-firmware-v1";doc["channel"]=ota_channel;
        auto item=doc["products"].to<JsonArray>().add<JsonObject>();
        item["id"]=release.product;item["version"]=release.version;item["sequence"]=release.sequence;
        item["url"]=release.url;item["bytes"]=release.bytes;item["sha256"]=release.checksum;
        if(ota_revision)item["chip_revision"]=ota_revision;
        item["patch_notes"]["de"]=release.notes_de;item["patch_notes"]["en"]=release.notes_en;
        std::string offer;serializeJson(doc,offer);
        saved=records.putString("offer",offer.c_str())!=0;
    }else if(records.isKey("offer"))saved=records.remove("offer");
    if(saved)records.putUInt("checked",checked_at);
    records.end();
}
void save_schedule_value(const char* key,unsigned value){
    Preferences records;
    if(records.begin("ps-firmware",false)){records.putUInt(key,value);records.end();}
}
// Do not query the WLAN coprocessor here: diagnostics must still be emitted
// when its RPC channel is the component that has stopped responding.
void update_trace(const char* phase,std::size_t bytes=0,int result=0){
    Serial.printf("[firmware-phase] at_ms=%lu phase=%s bytes=%u result=%d internal_free=%u internal_largest=%u stack_min=%u\n",
        static_cast<unsigned long>(millis()),phase,unsigned(bytes),result,
        unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),
        unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),unsigned(uxTaskGetStackHighWaterMark(nullptr)));
}
bool sequence_floor(unsigned& floor){
    Preferences records;
    // Open read/write to create this dedicated namespace on first boot; no settings erased.
    if(!records.begin("ps-firmware",false))return false;
    floor=std::max<unsigned>(firmware_sequence,records.getUInt("confirmed",0));records.end();return true;
}
bool allowed(const std::string& url){
    return url==feed||url.rfind(firmware_repository,0)==0||
        url.rfind("https://release-assets.githubusercontent.com/",0)==0||url.rfind("https://objects.githubusercontent.com/",0)==0;
}
bool open(HTTPClient& http,NetworkClientSecure& client,const std::string& source){
    std::string url=source;client.useBuiltinCACertBundle();client.setHandshakeTimeout(10);client.setTimeout(15000);
    for(unsigned i=0;i<5;++i){
        if(!allowed(url))return false;
        http.setConnectTimeout(10000);http.setTimeout(15000);http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
        if(!http.begin(client,url.c_str()))return false;
        const char* headers[]={"Location","Transfer-Encoding","Content-Encoding"};http.collectHeaders(headers,3);
        http.addHeader("Accept-Encoding","identity");http.setUserAgent("PlaneSlate-Firmware/1");
        update_trace("http_get_start",i);
        const int code=http.GET();update_trace("http_get_end",i,code);if(code==200)return true;
        if(code!=301&&code!=302&&code!=307&&code!=308)return false;
        url=http.header("Location").c_str();http.end();
    }
    return false;
}
class OtaTarget final:public FirmwareTarget {
    const esp_partition_t* partition_=esp_ota_get_next_update_partition(nullptr);
    esp_ota_handle_t handle_=0;bool active_=false,sealed_=false;
    FirmwareError error_=FirmwareError::none;int sdk_=0;
public:
    bool begin(std::size_t size)override{
        if(!partition_||size>partition_->size)return false;
        if(!ota_partition_usable(partition_)){
            sdk_=ESP_ERR_NOT_SUPPORTED;return false;
        }
        update_trace("erase_start",size);
        sdk_=esp_ota_begin(partition_,size,&handle_);active_=sdk_==ESP_OK;
        update_trace("erase_end",size,sdk_);return active_;
    }
    bool write(const char* data,std::size_t size)override{if(!active_)return false;sdk_=esp_ota_write(handle_,data,size);return sdk_==ESP_OK;}
    bool verify(const FirmwareRelease& r)override{
        if(!active_)return false;
        sdk_=esp_ota_end(handle_);active_=false;if(sdk_!=ESP_OK){error_=FirmwareError::sdk_end;return false;}
        return readback(r);
    }
    bool readback(const FirmwareRelease& r){
        picosha2::hash256_one_by_one hash;std::array<char,4096> buffer{};
        const auto marker=firmware_marker(r);std::string tail;bool found=false;
#if (defined(PLANESLATE_MINI_P4_V13) || defined(PLANESLATE_PLUS_P4_V13))
        const std::string hardware_marker=compiled_firmware_hardware;
        const auto overlap=std::max(marker.size(),hardware_marker.size());
        bool hardware_found=false;
#else
        const auto overlap=marker.size();
#endif
        for(std::size_t offset=0;offset<r.bytes;){
            const auto n=std::min(buffer.size(),r.bytes-offset);
            sdk_=esp_partition_read(partition_,offset,buffer.data(),n);if(sdk_!=ESP_OK){error_=FirmwareError::partition_read;return false;}
            hash.process(buffer.data(),buffer.data()+n);
            tail.append(buffer.data(),n);found=found||tail.find(marker)!=std::string::npos;
#if (defined(PLANESLATE_MINI_P4_V13) || defined(PLANESLATE_PLUS_P4_V13))
            hardware_found=hardware_found||tail.find(hardware_marker)!=std::string::npos;
#endif
            if(tail.size()>overlap)tail.erase(0,tail.size()-overlap);
            offset+=n;delay(0);
        }
        hash.finish();if(!found
#if (defined(PLANESLATE_MINI_P4_V13) || defined(PLANESLATE_PLUS_P4_V13))
            ||!hardware_found
#endif
        ){error_=FirmwareError::marker;return false;}
        sealed_=picosha2::get_hash_hex_string(hash)==r.checksum;if(!sealed_)error_=FirmwareError::readback_hash;return sealed_;
    }
    bool activate()override{if(!sealed_)return false;sdk_=esp_ota_set_boot_partition(partition_);return sdk_==ESP_OK;}
    void abort()override{if(active_)esp_ota_abort(handle_);active_=false;}
    FirmwareError error()const override{return error_;}
    int sdk_error()const override{return sdk_;}
};
// Compare downloaded bytes with the existing inactive image. No OTA handle,
// erase, write or boot selection is possible through this diagnostic target.
class StoredImageTarget final:public FirmwareTarget {
    const esp_partition_t* partition_=esp_ota_get_next_update_partition(nullptr);
    std::size_t offset_=0,expected_=0;OtaTarget reader_;int sdk_=0;
public:
    bool begin(std::size_t size)override{expected_=size;return partition_&&size<=partition_->size;}
    bool write(const char* data,std::size_t size)override{
        if(!partition_||offset_>expected_||size>expected_-offset_)return false;
        std::array<char,4096> block{};
        for(std::size_t at=0;at<size;){const auto count=std::min(block.size(),size-at);
            sdk_=esp_partition_read(partition_,offset_+at,block.data(),count);
            if(sdk_!=ESP_OK||!std::equal(block.data(),block.data()+count,data+at))return false;
            at+=count;
        }
        offset_+=size;return true;
    }
    bool verify(const FirmwareRelease& r)override{return offset_==r.bytes&&reader_.readback(r);}
    bool activate()override{return false;}
    void abort()override{}
    FirmwareError error()const override{return reader_.error();}
    int sdk_error()const override{return sdk_?sdk_:reader_.sdk_error();}
};
void status(const char* next,const char* detail){std::lock_guard<std::mutex> guard(mutex);state=next;message=detail;}
void check_diagnostics(const char* phase){
    Serial.printf("[firmware-check] phase=%s wifi=%d internal_free=%u internal_largest=%u psram_free=%u stack_min=%u\n",phase,int(WiFi.status()),
        unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),
        unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),
        unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)),unsigned(uxTaskGetStackHighWaterMark(nullptr)));
}
}
bool firmware_update_busy(){std::lock_guard<std::mutex> guard(mutex);return running||!pending.empty()||state=="rebooting";}
void schedule_firmware_check(bool online){
#if !defined(PLANESLATE_MICRO_466) && !defined(PLANESLATE_MICRO_240)
    const auto epoch=std::time(nullptr);
    if(!online||epoch<1704067200)return;
    const unsigned now=epoch;
    std::lock_guard<std::mutex> guard(mutex);
    if(running||!pending.empty()||state=="rebooting")return;
    load_schedule();
    if(!firmware_check_due(now,checked_at)||(now<next_attempt&&now+3600>=next_attempt))return;
    if(!ota_hardware_matches()||!ota_partition_usable(esp_ota_get_next_update_partition(nullptr)))return;
    pending="check";next_attempt=now+3600;
#endif
}
FirmwareNotice firmware_notice(bool german,bool include_dismissed){
    std::lock_guard<std::mutex> guard(mutex);
    if(state!="available"||running||!pending.empty()||!release.has_notes()||
       (!include_dismissed&&release.sequence<=dismissed))return {};
    return {release.sequence,release.version,german?release.notes_de:release.notes_en};
}
bool firmware_update_progress(TransferProgress& result){
    std::lock_guard<std::mutex> guard(mutex);
    if(!installing&&(!finished_at||millis()-finished_at>=4000))return false;
    const auto phase=state=="error"?TransferPhase::failed:state=="rebooting"?TransferPhase::complete:state=="verifying"?TransferPhase::verifying:TransferPhase::receiving;
    result={phase,received,release.bytes,0,0};return true;
}
SetupResponse firmware_update_action(const std::string& wire){
    JsonDocument input,reply;
    if(!detail::parse(input,wire)||!input["op"].is<const char*>())return {400,"{\"error\":\"Invalid action\"}"};
    auto op=input["op"].as<std::string>();
    const bool from_notice=op=="notice-install"||op=="notice-later";
    if(from_notice?input.size()!=2||!input["sequence"].is<unsigned>():input.size()!=1)
        return {400,"{\"error\":\"Invalid action\"}"};
    std::lock_guard<std::mutex> guard(mutex);
    if(from_notice){
        if(state!="available"||!release.has_notes()||input["sequence"].as<unsigned>()!=release.sequence||
           running||!pending.empty())return {409,"{\"error\":\"The offered firmware changed\"}"};
        if(op=="notice-later"){
            load_schedule();dismissed=std::max(dismissed,release.sequence);
            save_schedule_value("dismissed",dismissed);
            return {200,"{}"};
        }
        op="install";
    }
    if(op=="check"||op=="install"||op=="diagnose_inactive"||op=="diagnose_stream"){
        if(running||!pending.empty()||state=="rebooting")return {409,"{\"error\":\"Firmware update busy\"}"};
        if(op=="install"&&state!="available")return {409,"{\"error\":\"Check for updates first\"}"};
        if(op=="check")release={};
        pending=op;state="queued";message="Update queued.";received=0;error_code="none";sdk_error=0;verify_free_before=verify_free_after_tls=0;inactive_check={};diagnostic_version.clear();diagnostic_hash.clear();diagnostic_expected.clear();
        installing=op=="install";finished_at=0;
    }else if(op!="status")return {400,"{\"error\":\"Invalid action\"}"};
    reply["state"]=state;reply["message"]=message;reply["installed_version"]=firmware_version;
    reply["version"]=release.version;reply["received"]=received;reply["bytes"]=release.bytes;
    reply["patch_notes"]["de"]=release.notes_de;reply["patch_notes"]["en"]=release.notes_en;
    reply["error_code"]=error_code;reply["sdk_error"]=sdk_error;
    reply["verify_free_before"]=verify_free_before;reply["verify_free_after_tls"]=verify_free_after_tls;
    reply["inactive_check"]["tls_open"]=inactive_check.tls_open;reply["inactive_check"]["with_tls"]=inactive_check.with_tls;
    reply["inactive_check"]["without_tls"]=inactive_check.without_tls;reply["inactive_check"]["image_bytes"]=inactive_check.bytes;
    reply["diagnostic_version"]=diagnostic_version;reply["diagnostic_sha256"]=diagnostic_hash;reply["diagnostic_expected_sha256"]=diagnostic_expected;
    std::string result;serializeJson(reply,result);return {200,result};
}
void tick_firmware_update(){
    std::string op;FirmwareRelease candidate;
    {std::lock_guard<std::mutex> guard(mutex);if(pending.empty())return;op=pending;pending.clear();
     running=true;candidate=release;if(op=="check")load_schedule();}
    update_trace(op.c_str());
    if(op=="check")check_diagnostics("start");
    if(!ota_hardware_matches())status("error","Firmware OTA is unavailable for this chip revision.");
    else if(WiFi.status()!=WL_CONNECTED||std::time(nullptr)<1704067200)status("error","Wi-Fi or valid clock unavailable.");
    else {
        HTTPClient http;NetworkClientSecure client;ReleaseMetrics metrics;
        status(op=="check"?"checking":"installing",op=="check"?"Checking firmware…":"Installing firmware…");
        const bool opened=open(http,client,op=="install"?candidate.url:feed);
        if(!opened&&op!="diagnose_inactive")status("error","Official firmware download unavailable.");
        else if(op=="diagnose_inactive"){
            // Read-only SDK image verification; never erase, write or select a boot slot.
            const auto* partition=esp_ota_get_next_update_partition(nullptr);
            esp_image_metadata_t metadata{};InactiveCheck check;check.tls_open=opened;
            unsigned before=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
            if(partition&&opened){const esp_partition_pos_t position{partition->address,partition->size};check.with_tls=esp_image_verify(ESP_IMAGE_VERIFY_SILENT,&position,&metadata);}
            http.end();client.stop();
            unsigned after=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
            if(partition){const esp_partition_pos_t position{partition->address,partition->size};check.without_tls=esp_image_verify(ESP_IMAGE_VERIFY_SILENT,&position,&metadata);check.bytes=metadata.image_len;}
            std::lock_guard<std::mutex> guard(mutex);inactive_check=check;verify_free_before=before;verify_free_after_tls=after;
            state="diagnosed";message="Inactive image checked; nothing written or activated.";
        }
        else if(op=="diagnose_stream"){
            const auto* partition=esp_ota_get_next_update_partition(nullptr);std::string manifest;FirmwareRelease reference;
            const auto size=http.getSize();
            bool ok=partition&&size>0&&size<=16384&&release_stream(http,client,size,[&](const std::uint8_t* data,std::size_t count){manifest.append(reinterpret_cast<const char*>(data),count);return true;},metrics);
            http.end();client.stop();
            // A historical official reference is allowed only for this read-only
            // comparison. It never enters release or the normal install path.
            ok=ok&&firmware_manifest(manifest,product.id,0,partition->size,reference,ota_revision);
            if(!ok)status("error","Official reference unavailable for read-only comparison.");
            else {
                {std::lock_guard<std::mutex> guard(mutex);diagnostic_version=reference.version;diagnostic_expected=reference.checksum;}
                StoredImageTarget target;FirmwareUpdate comparison(target,reference);ReleaseMetrics download;
                ok=open(http,client,reference.url)&&http.getSize()==static_cast<int>(reference.bytes)&&comparison.begin();
                ok=ok&&release_stream(http,client,reference.bytes,[&](const std::uint8_t* data,std::size_t count){
                    if(!comparison.write(reinterpret_cast<const char*>(data),count))return false;
                    std::lock_guard<std::mutex> guard(mutex);received=comparison.received();return true;
                },download);
                http.end();client.stop();if(ok)ok=comparison.verify(); // Deliberately never finish()/activate().
                std::lock_guard<std::mutex> guard(mutex);state=ok?"diagnosed":"error";
                diagnostic_hash=comparison.computed_checksum();sdk_error=target.sdk_error();
                error_code=comparison.error()==FirmwareError::none?(ok?"none":"download"):firmware_error_name(comparison.error());
                message=ok?"Read-only stream and stored image verified; nothing activated.":"Read-only comparison failed at "+error_code;
            }
        }
        else if(op=="check"){
            const int size=http.getSize();std::string body;
            const auto* partition=esp_ota_get_next_update_partition(nullptr);
            bool ok=size>0&&size<=16384&&partition&&release_stream(http,client,size,[&](const std::uint8_t* p,std::size_t n){body.append(reinterpret_cast<const char*>(p),n);return true;},metrics);
            // Release TLS buffers before allocating the manifest's JSON document.
            http.end();client.stop();
            log_release_metrics("firmware-check-download",metrics);check_diagnostics("manifest");
            unsigned minimum=0;
            const bool valid_body=ok&&sequence_floor(minimum);
            ok=valid_body&&firmware_manifest(body,product.id,minimum,partition->size,candidate,ota_revision);
            if(ok){std::lock_guard<std::mutex> guard(mutex);release=candidate;state="available";message="Firmware update available.";}
            else if(valid_body&&minimum==firmware_sequence&&minimum>0&&
                    firmware_manifest(body,product.id,minimum-1,partition->size,candidate,ota_revision)&&
                    candidate.sequence==minimum&&candidate.version==firmware_version){
                std::lock_guard<std::mutex> guard(mutex);release=candidate;
#if defined(PLANESLATE_MINI) && defined(PLANESLATE_DIAGNOSTIC_WIFI_BGN) && defined(PLANESLATE_DIAGNOSTIC_OTA_REINSTALL)
                // Local hardware test only. Reinstall exactly the current official
                // release; never lower the confirmed sequence or accept an older
                // version. The ordinary install/erase/write/verify/boot path follows.
                state="available";message="Diagnostic reinstall of current official firmware available.";
                update_trace("diagnostic_current_reinstall",candidate.bytes);
#else
                state="current";message="Up to date";
#endif
            }
            else status("error","No newer compatible firmware or invalid manifest.");
        }else{
            OtaTarget target;FirmwareUpdate update(target,candidate);
            bool ok=http.getSize()==static_cast<int>(candidate.bytes)&&update.begin();
            update_trace("stream_start",0,ok?ESP_OK:target.sdk_error());
            std::size_t next_trace=0;
            ok=ok&&release_stream(http,client,candidate.bytes,[&](const std::uint8_t* p,std::size_t n){
                if(!update.write(reinterpret_cast<const char*>(p),n))return false;
                if(update.received()>=next_trace){update_trace("stream_progress",update.received());next_trace=update.received()+262144;}
                std::lock_guard<std::mutex> guard(mutex);received=update.received();return true;
            },metrics);
            update_trace("stream_end",update.received(),ok?ESP_OK:target.sdk_error());
            const auto before=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
            // Verification needs memory and hashing resources, not the completed TLS session.
            http.end();client.stop();
            {std::lock_guard<std::mutex> guard(mutex);verify_free_before=before;verify_free_after_tls=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);}
            const auto at=esp_timer_get_time();
            if(ok){status("verifying","Verifying firmware…");ok=update.finish();}
            Serial.printf("[firmware-verify] final_us=%llu ok=%u\n",(unsigned long long)(esp_timer_get_time()-at),unsigned(ok));
            log_release_metrics("firmware-download",metrics);
            if(ok){status("rebooting","Firmware installed. Restarting…");http.end();delay(1000);ESP.restart();}
            else {
                std::lock_guard<std::mutex> guard(mutex);state="error";
                error_code=update.error()==FirmwareError::none?"download":firmware_error_name(update.error());sdk_error=target.sdk_error();
                message=update.error()==FirmwareError::target_begin&&sdk_error==ESP_ERR_NOT_SUPPORTED?
                    "USB firmware installation required to update the flash layout. Settings and SD content can be preserved.":
                    "Firmware update failed at "+error_code+" (SDK "+std::to_string(sdk_error)+"). Previous firmware retained.";
            }
        }
        http.end();
    }
    if(op=="check")check_diagnostics("finished");
    std::lock_guard<std::mutex> guard(mutex);
    if(op=="check"&&(state=="current"||state=="available")){
        checked_at=std::time(nullptr);
        save_check_result();
    }
    running=false;if(installing){installing=false;finished_at=millis();}
}
void firmware_boot_health(bool healthy){boot_healthy=healthy;health_start=millis();}
void tick_firmware_health(){
    if(!health_start||millis()-health_start<30000)return;
    health_start=0;esp_ota_img_states_t state;
    if(esp_ota_get_state_partition(esp_ota_get_running_partition(),&state)!=ESP_OK||state!=ESP_OTA_IMG_PENDING_VERIFY)return;
    if(boot_healthy&&ESP.getFreeHeap()>32768){
        Preferences records;bool persisted=records.begin("ps-firmware",false);
        if(persisted){
            const auto sequence=std::max<unsigned>(firmware_sequence,records.getUInt("confirmed",0));
            persisted=records.putUInt("confirmed",sequence)==sizeof(unsigned);records.end();
        }
        if(!persisted||esp_ota_mark_app_valid_cancel_rollback()!=ESP_OK)esp_ota_mark_app_invalid_rollback_and_reboot();
    }else esp_ota_mark_app_invalid_rollback_and_reboot();
}
}
