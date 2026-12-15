#include "planeslate/sd_transfer.hpp"
#include "planeslate/services.hpp"
#include "planeslate/json_helpers.hpp"
#include "planeslate/private_livery.hpp"
#include <picosha2.h>
#include <algorithm>
#include <cstring>
#include <new>
#if defined(ARDUINO_ARCH_ESP32)
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#endif

namespace planeslate {
using namespace detail;
namespace {
bool hash_valid(const std::string& value) {
    return value.size() == 64 && value.find_first_not_of("0123456789abcdef") == std::string::npos;
}
bool version_valid(const std::string& value) {
    return !value.empty() && value.size() <= 48 && value.front() != '.' && value.back() != '.' && value.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.") == std::string::npos;
}
struct Asset {
    LiveryResult result;
    std::size_t bytes = 0;
};
bool asset_valid(Files& files, const Asset& asset) {
    auto input = files.open(asset.result.path);
    if (!input) return false;
    picosha2::hash256_one_by_one hash;
    // Validation can be nested inside lookup; preserve the bounded worker stack.
    std::array<char, 1024> buffer{};
    std::array<unsigned char, 24> header{};
    std::size_t total = 0;
    for (;;) {
        int n = input->read(buffer.data(), buffer.size());
        if (n < 0) return false;
        if (!n) break;
        if (total + static_cast<unsigned>(n) > asset.bytes) return false;
        for (int i = 0; i < n && total + i < header.size(); ++i) header[total + i] = static_cast<unsigned char>(buffer[i]);
        total += n; hash.process(buffer.begin(), buffer.begin() + n);
    }
    hash.finish();
    constexpr unsigned char magic[] = {137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82};
    auto dimension = [&](unsigned offset) { return (static_cast<std::uint32_t>(header[offset]) << 24) | (static_cast<std::uint32_t>(header[offset+1]) << 16) | (static_cast<std::uint32_t>(header[offset+2]) << 8) | header[offset+3]; };
    return total == asset.bytes && total >= 24 && std::equal(std::begin(magic), std::end(magic), header.begin()) &&
        dimension(16) == asset.result.width && dimension(20) == asset.result.height && picosha2::get_hash_hex_string(hash) == asset.result.hash;
}
}
LiveryResult LiveryLibrary::lookup(const std::string& type, const std::string& airline, Layout layout, bool logo, const std::string& source_filename) {
    LiveryResult failure;
    if (!code(type, 1, 4) || (!airline.empty() && !code(airline, 3, 3)) || (!source_filename.empty()&&
        (logo||source_filename.size()>240||source_filename.front()=='.'||source_filename.find_first_of("/\\:")!=std::string::npos||
        source_filename.size()<5||source_filename.substr(source_filename.size()-4)!=".png"))) { failure.status = LiveryStatus::missing; return failure; }
    auto manifest = installed_manifest(files_, "library");
    if (manifest.status != ReadStatus::ok) return failure;
    failure.status = LiveryStatus::invalid;
    BudgetAllocator allocator(16384); JsonDocument doc(&allocator);
    if (!parse(doc, manifest.data) || doc["schema"] != 1 || !doc["version"].is<const char*>() || !doc["mapping_version"].is<const char*>() ||
        !doc["index"]["path"].is<const char*>() || !doc["index"]["sha256"].is<const char*>() || !doc["index"]["bytes"].is<unsigned>() || !doc["index"]["entries"].is<unsigned>()) return failure;
    const auto version = doc["version"].as<std::string>();
    if (!version_valid(version) || !version_valid(doc["mapping_version"].as<std::string>())) return failure;
    const auto path = doc["index"]["path"].as<std::string>(), digest = doc["index"]["sha256"].as<std::string>();
    const auto bytes = doc["index"]["bytes"].as<unsigned>(), entries = doc["index"]["entries"].as<unsigned>();
    const auto prefix = "library/generations/" + version + "/";
    if (!safe_relative_path(path) || path.compare(0, prefix.size(), prefix) != 0 || !hash_valid(digest) || bytes > 64 * 1024 * 1024 || entries > 100000) return failure;
    const auto index_key=version+":"+path+":"+digest+":"+std::to_string(bytes)+":"+std::to_string(entries);
    if(index_key_!=index_key)invalidate_index();
    const bool cached=index_rows_&&index_key_==index_key;
    std::unique_ptr<char[]> warm_text;
    std::unique_ptr<IndexRow[]> warm_rows;
    if(cache_index_&&!cached&&bytes<=8*1024*1024&&entries<=32768){
        warm_rows.reset(new(std::nothrow) IndexRow[entries]);
        if(warm_rows&&bytes<=1024*1024)warm_text.reset(new(std::nothrow) char[bytes]);
    }
    auto input = cached&&index_text_?std::unique_ptr<Reader>{}:files_.open(path);
    if ((!cached||!index_text_)&&!input) return failure;
    std::optional<Asset> exact, silhouette;
    picosha2::hash256_one_by_one hash;
    std::array<char, 1024> buffer{};
    std::string line;
    std::size_t total = 0;
    unsigned count = 0;
    unsigned row_start=0;
    auto consume = [&]() {
        if (line.empty() || ++count > entries) return false;
#if defined(ARDUINO_ARCH_ESP32)
        if(count%64==0)vTaskDelay(1);
#endif
        BudgetAllocator item_allocator(8192); JsonDocument item(&item_allocator);
        if (!parse(item, line) || !item["type"].is<const char*>() || !item["airline"].is<const char*>() || !item["layout"].is<const char*>()) return false;
        auto item_type = item["type"].as<std::string>(), item_airline = item["airline"].as<std::string>(), item_layout = item["layout"].as<std::string>();
        if(!item["source_filename"].isNull()){
            if(!item["source_filename"].is<const char*>())return false;
            const auto filename=item["source_filename"].as<std::string>();
            if(filename.size()<5||filename.size()>240||filename.front()=='.'||filename.find_first_of("/\\:")!=std::string::npos||filename.substr(filename.size()-4)!=".png")return false;
        }
        if (!code(item_type, 1, 4) || (item_airline != "*" && !code(item_airline, 3, 3)) || (item_layout != "compact" && item_layout != "large")) return false;
        if (!item["path"].is<const char*>() || !item["sha256"].is<const char*>() || !item["bytes"].is<unsigned>() || !item["width"].is<unsigned>() || !item["height"].is<unsigned>()) return false;
        Asset asset;
        asset.result.path = item["path"].as<std::string>(); asset.result.hash = item["sha256"].as<std::string>(); asset.result.version = version;
        asset.result.width = item["width"].as<unsigned>(); asset.result.height = item["height"].as<unsigned>(); asset.bytes = item["bytes"].as<unsigned>(); asset.result.bytes = asset.bytes;
        if (!safe_relative_path(asset.result.path) || asset.result.path.compare(0, prefix.size(), prefix) != 0 || asset.result.path.size() < 4 || asset.result.path.substr(asset.result.path.size() - 4) != ".png" ||
            !hash_valid(asset.result.hash) || !asset.bytes || asset.bytes > 4 * 1024 * 1024 || !asset.result.width || asset.result.width > 2048 || !asset.result.height || asset.result.height > 2048) return false;
        const auto asset_type=item["asset_type"] | "livery";
        if(warm_rows){auto& row=warm_rows[count-1];row.offset=row_start;row.length=line.size();
            std::memset(row.type,0,sizeof(row.type));std::memcpy(row.type,item_type.data(),item_type.size());row.compact=item_layout=="compact";
            if(!warm_text)picosha2::hash256(line.begin(),line.end(),row.digest.begin(),row.digest.end());}
        const bool registration_asset=std::string(asset_type)=="registration_livery";
        if (registration_asset ? (logo||source_filename.empty()) : std::string(asset_type) != (logo ? "airline_logo" : "livery")) return true;
        if (logo && (item["review_status"] != "cleared" || item_airline == "*")) return true;
        if (item_type != type || item_layout != (layout == Layout::compact ? "compact" : "large")) return true;
        if ((!source_filename.empty()&&item["source_filename"]==source_filename)||(source_filename.empty()&&item_airline==airline)) {
            // Several ICAO aliases can reference the same original image.
            if(exact&&(!source_filename.empty()?exact->result.hash!=asset.result.hash:true))return false;
            asset.result.status=LiveryStatus::exact;exact=asset;
        }
        if (source_filename.empty()&&item_airline == "*") { if (silhouette) return false; asset.result.status = LiveryStatus::silhouette; silhouette = asset; }
        return true;
    };
    if(cached){
        for(unsigned i=0;i<index_count_;++i){const auto& row=index_rows_[i];
            if(type==row.type&&row.compact==(layout==Layout::compact)){
                if(index_text_)line.assign(index_text_.get()+row.offset,row.length);
                else{
                    if(!input->seek(row.offset))return failure;line.resize(row.length);unsigned offset=0;
                    while(offset<row.length){const auto n=input->read(line.data()+offset,row.length-offset);if(n<=0)return failure;offset+=unsigned(n);}
                    std::array<unsigned char,32> digest{};picosha2::hash256(line.begin(),line.end(),digest.begin(),digest.end());
                    if(digest!=row.digest)return failure;
                }
                if(!consume())return failure;
            }
        }
    }else for (;;) {
        int n = input->read(buffer.data(), buffer.size());
        if (n < 0) return failure;
        if (!n) break;
        total += n; if (total > bytes) return failure;
        if(warm_text)std::memcpy(warm_text.get()+total-n,buffer.data(),n);
        hash.process(buffer.begin(), buffer.begin() + n);
        for (int i = 0; i < n; ++i) {
            if (buffer[i] == '\n') { if (!consume()) return failure; line.clear();row_start=total-n+i+1; }
            else { line += buffer[i]; if (line.size() > 1024) return failure; }
        }
    }
    if(!cached){
        hash.finish();
        if (!line.empty() || total != bytes || count != entries || picosha2::get_hash_hex_string(hash) != digest) return failure;
        if(warm_rows){index_key_=index_key;index_text_=std::move(warm_text);index_rows_=std::move(warm_rows);index_count_=entries;index_bytes_=bytes;}
    }
    auto resolve = [&](std::optional<Asset>& asset) {
        if (asset) asset->result.path = installed_livery_path(files_, asset->result.path, asset->result.hash, asset->bytes);
    };
    resolve(exact); resolve(silhouette);
    if (exact && asset_valid(files_, *exact)) return exact->result;
    if (silhouette && asset_valid(files_, *silhouette)) { silhouette->result.exact_missing = !exact && !airline.empty(); return silhouette->result; }
    failure.version = version;
    if (!exact && !silhouette) { failure.status = LiveryStatus::missing; failure.exact_missing = !airline.empty(); }
    return failure;
}
LiveryResult LiveryLibrary::private_aircraft(const Aircraft& a) {
    // Exact paths only, never a directory scan or a catalog/update dependency.
    // Preserve '-' and '+': different registrations must not collapse together.
    const auto filename=private_livery_filename(a.type_icao,a.registration);
    LiveryResult result;
    if(filename.empty())return result;
    result.path="custom/liveries/"+filename;
    auto input=files_.open(result.path);
    if(!input){result.path+=".previous";input=files_.open(result.path);}
    if(!input)return {};
    // Bound reads and stack use on Micro. The normal PNG decoder subsequently
    // checks chunks/CRC, supported encoding and visibility before publishing.
    std::array<char,1024> buffer{};std::array<unsigned char,33> header{};
    picosha2::hash256_one_by_one hash;unsigned total=0;
    for(;;){
        const int n=input->read(buffer.data(),buffer.size());if(n<0)return {};if(!n)break;
        if(unsigned(n)>4*1024*1024-total)return {};
        for(unsigned i=0;i<unsigned(n)&&total+i<header.size();++i)header[total+i]=static_cast<unsigned char>(buffer[i]);
        total+=unsigned(n);hash.process(buffer.begin(),buffer.begin()+n);
#if defined(ARDUINO_ARCH_ESP32)
        if(total%(32*1024)==0)vTaskDelay(1);
#endif
    }
    constexpr unsigned char magic[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82};
    const auto dimension=[&](unsigned offset){return (unsigned(header[offset])<<24)|(unsigned(header[offset+1])<<16)|(unsigned(header[offset+2])<<8)|header[offset+3];};
    const auto width=dimension(16),height=dimension(20);
    if(total<45||!std::equal(std::begin(magic),std::end(magic),header.begin())||
       !width||width>2048||!height||height>2048||header[24]!=8||
       (header[25]!=2&&header[25]!=6)||header[26]||header[27]||header[28])return {};
    hash.finish();result.hash=picosha2::get_hash_hex_string(hash);result.bytes=total;
    result.width=width;result.height=height;result.version="private";result.status=LiveryStatus::exact;
    return result;
}
LiveryResult LiveryLibrary::aircraft(const Aircraft& a,Layout layout,bool allow_private) {
    if(allow_private){auto result=private_aircraft(a);if(result.status==LiveryStatus::exact)return result;}
    if(a.catalog&&!a.catalog->livery_filename.empty()){
        auto result=lookup(a.type_icao,{},layout,false,a.catalog->livery_filename);
        if(result.status==LiveryStatus::exact)return result;
    }
    if(a.catalog&&!a.catalog->airline_id.empty()&&a.catalog->airline_icao.empty()&&!a.catalog->master_name.empty()){
        auto result=lookup(a.type_icao,{},layout,false,a.catalog->master_name+"_"+a.catalog->airline_name+".png");
        if(result.status==LiveryStatus::exact)return result;
    }
    auto result=lookup(a.type_icao,livery_airline(a),layout);
    if(result.status==LiveryStatus::exact||!a.catalog||!a.catalog->registration_airline||a.airline_icao.empty())return result;
    // A missing registered Airline image can still fall back to an intact
    // callsign-Airline image before the neutral master is used.
    auto fallback=lookup(a.type_icao,a.airline_icao,layout);
    return fallback.status==LiveryStatus::exact?fallback:result;
}
} // namespace planeslate
