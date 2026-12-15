#include "planeslate/registration_identity.hpp"
#include "planeslate/catalog_library.hpp"
#include "planeslate/directory_files.hpp"
#include "planeslate/radar_categories.hpp"
#include "planeslate/special_categories.hpp"
#include "planeslate/sd_transfer.hpp"
#include "planeslate/json_helpers.hpp"
#include "planeslate/images.hpp"
#include <algorithm>
#include <array>
#include <cerrno>
#include <new>

namespace planeslate {
namespace {
constexpr unsigned index_bytes=256, row_limit=8192;
constexpr unsigned alliance_chunk_chars=3000, alliance_data_limit=4u*1024*1024;
constexpr char alliance_row_prefix[]="named:__planeslate_alliances_";
class CatalogReadBuffer {
    char* data_;
public:
    explicit CatalogReadBuffer(std::size_t bytes):data_(
#if defined(PLANESLATE_MICRO)
        static_cast<char*>(heap_caps_malloc(bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT))
#else
        new(std::nothrow) char[bytes]
#endif
    ){}
    ~CatalogReadBuffer(){
#if defined(PLANESLATE_MICRO)
        heap_caps_free(data_);
#else
        delete[] data_;
#endif
    }
    char* data()const{return data_;}
    CatalogReadBuffer(const CatalogReadBuffer&)=delete;
    CatalogReadBuffer& operator=(const CatalogReadBuffer&)=delete;
};
bool table_ok(const std::string& table) {
    return table=="aircraft"||table=="airlines"||table=="aliases"||table=="registrations";
}
bool digest_ok(const std::string& s) {
    return s.size()==64&&s.find_first_not_of("0123456789abcdef")==std::string::npos;
}
bool key_ok(const std::string& table,const std::string& key) {
    if(table=="airlines"&&key.compare(0,6,"named:")==0)
        return key.size()>6&&key.size()<=86&&key.substr(6).find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")==std::string::npos;
    if(table=="aliases")return key.size()==7&&key.compare(0,5,"IATA:")==0&&key.substr(5).find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")==std::string::npos;
    if(table=="registrations"&&military_registration(key))return true;
    const auto max=table=="registrations"?16u:table=="aircraft"?4u:3u;
    const auto min=table=="airlines"?3u:2u;
    return key.size()>=min&&key.size()<=max&&key.find_first_not_of(table=="airlines"?"ABCDEFGHIJKLMNOPQRSTUVWXYZ":"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")==std::string::npos;
}
bool read_exact(Reader& input,char* data,std::size_t size) {
    std::size_t at=0;
    while(at<size){const int n=input.read(data+at,size-at);if(n<=0)return false;at+=n;}
    return true;
}
bool matches(Files& files,JsonVariantConst meta,std::string& error) {
    return verify_file_sha256(files, meta["path"].as<std::string>(), meta["bytes"].as<unsigned>(),
                              meta["sha256"].as<std::string>(), &error);
}
bool index_row(JsonDocument& row,const std::array<char,index_bytes>& bytes,const std::string& table,unsigned data_bytes) {
    if(bytes.back()!='\n'||!detail::parse(row,std::string(bytes.data(),bytes.size()))||row.size()!=4||
       !row["key"].is<const char*>()||!key_ok(table,row["key"].as<std::string>())||
       !row["offset"].is<unsigned>()||!row["bytes"].is<unsigned>()||!digest_ok(row["sha256"].as<std::string>()))return false;
    const auto size=row["bytes"].as<unsigned>(),offset=row["offset"].as<unsigned>();
    return size>0&&size<=row_limit&&offset<=data_bytes&&size<=data_bytes-offset;
}
}
bool validate_catalog_manifest(Files& files,const std::string& raw,bool verify_files,std::string* error) {
    if(error)error->clear();
    auto fail=[&](const std::string& reason){if(error)*error=reason;return false;};
    detail::BudgetAllocator allocator(24576,true);JsonDocument doc(&allocator);
    if(raw.size()>4096)return fail("Catalog manifest too large");
    if(!detail::parse(doc,raw))return fail("Catalog manifest parse or allocation failed");
    if(doc["schema"]!=1||doc["format"]!="planeslate-catalog-v1"||
       !doc["sequence"].is<unsigned>()||!doc["sequence"].as<unsigned>()||!doc["revision"].is<unsigned>()||
       !doc["assets_revision"].is<unsigned>()||(!doc["airports"].isUnbound()?(doc["requires"]["catalog_reader"]!=3&&doc["requires"]["catalog_reader"]!=4):doc["requires"]["catalog_reader"]!=(doc["places"].isUnbound()?1:2))||
       doc["products"].size()!=2||doc["products"][0]!="micro_360"||doc["products"][1]!="mini_800"||doc["tables"].size()!=4)return fail("Catalog manifest schema invalid");
    const auto version=doc["version"].as<std::string>();
    if(version.empty()||version.size()>48||version.front()=='.'||version.back()=='.'||
       version.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.")!=std::string::npos)return fail("Catalog version invalid");
    const auto prefix="catalog/generations/"+version+"/";
    if(!doc["alliances"].isUnbound()){
        const auto meta=doc["alliances"];
        if(!meta.is<JsonObjectConst>()||meta.size()!=2||
           !meta["bytes"].is<unsigned>()||!meta["bytes"].as<unsigned>()||meta["bytes"].as<unsigned>()>alliance_data_limit||
           !digest_ok(meta["sha256"].as<std::string>()))return fail("Alliance catalog metadata invalid");
    }
    if(!doc["airports"].isUnbound()){
        const auto meta=doc["airports"];
        if(!meta.is<JsonObjectConst>()||meta.size()!=3||meta["path"].as<std::string>()!=prefix+"airports.bin"||!meta["bytes"].is<unsigned>()||meta["bytes"].as<unsigned>()<16||meta["bytes"].as<unsigned>()>128u*1024*1024||!digest_ok(meta["sha256"].as<std::string>()))return fail("Airport catalog metadata invalid");
        std::string detail;if(verify_files&&!matches(files,meta,detail))return fail("Airport catalog checksum/read failed ("+detail+")");
    }
    if(!doc["places"].isUnbound()){
        const auto meta=doc["places"];
        if(!meta.is<JsonObjectConst>()||meta.size()!=3||meta["path"].as<std::string>()!=prefix+"cities.json.gz"||
           !meta["bytes"].is<unsigned>()||!meta["bytes"].as<unsigned>()||meta["bytes"].as<unsigned>()>4u*1024*1024||
           !digest_ok(meta["sha256"].as<std::string>()))return fail("Offline places metadata invalid");
        std::string detail;
        if(verify_files&&!matches(files,meta,detail))return fail("Offline places checksum/read failed ("+detail+")");
    }
    for(const char* name:{"aircraft","airlines","aliases","registrations"}){
        const auto table=doc["tables"][name];
        if(!table["entries"].is<unsigned>()||table["entries"].as<unsigned>()>100000||table["record_bytes"]!=index_bytes||table["max_row_bytes"]!=row_limit)return fail(std::string("Catalog table invalid: ")+name);
        const auto count=table["entries"].as<unsigned>();
        if((std::string(name)=="aircraft"||std::string(name)=="airlines")&&!count)return fail(std::string("Catalog table empty: ")+name);
        for(const char* kind:{"index","data"}){
            const auto meta=table[kind];const auto suffix=std::string(kind)=="index"?".idx":".jsonl";
            if(meta["path"].as<std::string>()!=prefix+name+suffix||!meta["bytes"].is<unsigned>()||
               meta["bytes"].as<unsigned>()>64u*1024*1024||!digest_ok(meta["sha256"].as<std::string>()))return fail(std::string("Catalog file metadata invalid: ")+name+suffix);
            std::string detail;
            if(verify_files&&!matches(files,meta,detail))return fail(std::string("Catalog file checksum/read failed: ")+name+suffix+" ("+detail+")");
        }
        if(table["index"]["bytes"].as<unsigned>()!=count*index_bytes)return fail(std::string("Catalog index length invalid: ")+name);
        if(!verify_files)continue;
        auto in=files.open(table["index"]["path"].as<std::string>());if(!in)return fail(std::string("Catalog index open failed: ")+name);
        std::string previous;unsigned offset=0;
        CatalogReadBuffer batch(4096);const unsigned batch_rows=batch.data()?4096/index_bytes:1;
        for(unsigned i=0;i<count;++i){
            std::array<char,index_bytes> bytes{};detail::BudgetAllocator index_budget(24576,true);JsonDocument row(&index_budget);
            if(batch.data()){
                if(i%batch_rows==0&&!read_exact(*in,batch.data(),std::min(batch_rows,count-i)*index_bytes))return fail(std::string("Catalog index read failed: ")+name);
                std::copy_n(batch.data()+(i%batch_rows)*index_bytes,index_bytes,bytes.data());
            }else if(!read_exact(*in,bytes.data(),bytes.size()))return fail(std::string("Catalog index read failed: ")+name);
            if(!index_row(row,bytes,name,table["data"]["bytes"].as<unsigned>())||
               row["offset"].as<unsigned>()!=offset||row["key"].as<std::string>()<=previous)return fail(std::string("Catalog index row invalid: ")+name+"/"+std::to_string(i));
            previous=row["key"].as<std::string>();offset+=row["bytes"].as<unsigned>();
        }
        if(offset!=table["data"]["bytes"].as<unsigned>())return fail(std::string("Catalog data length invalid: ")+name);
    }
    return true;
}
bool verify_catalog_generation(Files& files,const std::string& raw,std::string* error){
    auto* cache=files.catalog_verification_cache();
    if(cache&&cache->source_==&files&&cache->manifest_==raw){++cache->hits_;if(error)error->clear();return true;}
    if(cache){cache->invalidate();++cache->full_checks_;}
    const auto started=transfer_clock();const bool valid=validate_catalog_manifest(files,raw,true,error);
    if(cache){cache->verification_us_+=transfer_clock()-started;if(valid){cache->source_=&files;cache->manifest_=raw;}}
    return valid;
}
PlacesCatalog load_places_catalog(Files& files,std::function<std::uint8_t*(std::size_t)> allocate,std::function<void(std::uint8_t*)> release) {
    const auto raw=installed_manifest(files,"catalog");detail::BudgetAllocator manifest_budget(24576,true);JsonDocument manifest(&manifest_budget);
    if(!allocate||!release||raw.status!=ReadStatus::ok||!validate_catalog_manifest(files,raw.data,false)||deserializeJson(manifest,raw.data)||manifest["places"].isUnbound())return {};
    const auto meta=manifest["places"];const auto bytes=meta["bytes"].as<unsigned>();
    auto input=files.open(meta["path"].as<std::string>());if(!input)return {};
    auto* buffer=allocate(bytes);if(!buffer)return {};
    std::shared_ptr<const std::uint8_t> data(buffer,[release](const std::uint8_t* p){release(const_cast<std::uint8_t*>(p));});
    picosha2::hash256_one_by_one digest;std::size_t at=0;
    while(at<bytes){const auto wanted=std::min<std::size_t>(1024,bytes-at);const int n=input->read(reinterpret_cast<char*>(buffer+at),wanted);
        if(n<=0||static_cast<std::size_t>(n)>wanted)return {};digest.process(buffer+at,buffer+at+n);at+=n;}
    char extra;if(input->read(&extra,1)!=0)return {};digest.finish();
    if(picosha2::get_hash_hex_string(digest)!=meta["sha256"].as<std::string>())return {};
    return {std::move(data),bytes};
}
ReadStatus CatalogLibrary::activate(){
    const auto active=installed_manifest(files_,"catalog");
    if(active.status!=ReadStatus::ok){invalidate();return active.status;}
    const auto* shared_verification=files_.catalog_verification_cache();
    if(active.data!=manifest_||(shared_verification&&!shared_verification->verified(files_,active.data))){
        invalidate();
        // Verify a new generation once; individual rows are rechecked on every use.
        if(!verify_catalog_generation(files_,active.data))return ReadStatus::error;
        manifest_=active.data;
    }
    return ReadStatus::ok;
}
Blob CatalogLibrary::lookup(const std::string& table,const std::string& key) {
    if(!table_ok(table)||!key_ok(table,key))return {ReadStatus::missing,{}};
    const auto status=activate();
    if(status!=ReadStatus::ok)return {status,{}};
    detail::BudgetAllocator allocator(24576,true);JsonDocument manifest(&allocator);
    if(!detail::parse(manifest,manifest_))return {ReadStatus::error,{}};
    version_=manifest["version"].as<std::string>();const auto meta=manifest["tables"][table];
    auto in=files_.open(meta["index"]["path"].as<std::string>());if(!in)return {ReadStatus::error,{}};
    unsigned lo=0,hi=meta["entries"].as<unsigned>();
    while(lo<hi){
        const auto mid=lo+(hi-lo)/2;std::array<char,index_bytes> bytes{};detail::BudgetAllocator index_budget(24576,true);JsonDocument row(&index_budget);
        if(!in->seek(std::size_t(mid)*index_bytes)||!read_exact(*in,bytes.data(),bytes.size())||
           !index_row(row,bytes,table,meta["data"]["bytes"].as<unsigned>()))return {ReadStatus::error,{}};
        const auto found=row["key"].as<std::string>();
        if(found<key){lo=mid+1;continue;}if(found>key){hi=mid;continue;}
        auto data=files_.open(meta["data"]["path"].as<std::string>());if(!data||!data->seek(row["offset"].as<unsigned>()))return {ReadStatus::error,{}};
        std::string raw(row["bytes"].as<unsigned>(),'\0');detail::BudgetAllocator row_budget(24576,true);JsonDocument value(&row_budget);
        if(!read_exact(*data,raw.data(),raw.size())||sha256(raw)!=row["sha256"].as<std::string>()||
           !detail::parse(value,raw)||value["key"].as<std::string>()!=key)return {ReadStatus::error,{}};
        return {ReadStatus::ok,std::move(raw)};
    }
    return {ReadStatus::missing,{}};
}
struct CatalogLibrary::AllianceData {
    detail::BudgetAllocator allocator;
    JsonDocument data;
    bool valid=false;
    std::weak_ptr<const AirlineAlliance> last;
    explicit AllianceData(unsigned bytes):allocator(std::size_t(bytes)*2+65536,true),data(&allocator){}
};
std::shared_ptr<const AirlineAlliance> CatalogLibrary::alliance_for(const std::string& airline_id,ServiceRole role){
    if(role==ServiceRole::unknown||!key_ok("airlines",airline_id)||activate()!=ReadStatus::ok)return {};
    if(!alliance_data_){
        detail::BudgetAllocator budget(24576,true);JsonDocument manifest(&budget);
        if(!detail::parse(manifest,manifest_))return {};
        const auto meta=manifest["alliances"];
        const unsigned bytes=meta["bytes"]|0u;
        auto index=std::make_shared<AllianceData>(bytes);
        if(!bytes){alliance_data_=std::move(index);return {};}
        auto* data=static_cast<char*>(index->allocator.allocate(bytes));
        if(!data)return {};
        // Read through the regular catalog index so each chunk retains its row checksum.
        unsigned offset=0;
        for(unsigned chunk=0;offset<bytes;++chunk){
            auto number=std::to_string(chunk);
            const auto row=lookup("airlines",std::string(alliance_row_prefix)+std::string(4-number.size(),'0')+number);
            detail::BudgetAllocator row_budget(24576,true);JsonDocument decoded(&row_budget);
            if(row.status!=ReadStatus::ok||!detail::parse(decoded,row.data))break;
            const auto text=decoded["alliance_chunk"].as<JsonString>();
            const auto expected=std::min(alliance_chunk_chars,bytes-offset);
            if(text.isNull()||text.size()!=expected)break;
            std::copy_n(text.c_str(),expected,data+offset);
            offset+=expected;
        }
        picosha2::hash256_one_by_one hash;
        if(offset==bytes)hash.process(data,data+bytes);
        hash.finish();
        const bool verified=offset==bytes&&picosha2::get_hash_hex_string(hash)==meta["sha256"].as<std::string>();
        index->valid=verified&&!deserializeJson(index->data,data,bytes,DeserializationOption::NestingLimit(5))&&
            index->data["schema"]==1&&index->data["memberships"].is<JsonArray>()&&index->data["records"].is<JsonArray>();
        index->allocator.deallocate(data);
        if(!index->valid)return {};
        alliance_data_=std::move(index);
    }
    auto index=alliance_data_;
    if(!index->valid)return {};
    const auto typed=index->data["typed_memberships"];
    const auto memberships=typed.is<JsonArrayConst>()?typed.as<JsonArrayConst>():index->data["memberships"].as<JsonArrayConst>();
    const char* id=nullptr;
    for(auto member:memberships){
        auto type=service_role(member["alliance_type"]|"passenger");
        if(type==role&&member["airline_id"]==airline_id){id=member["alliance_id"].as<const char*>();break;}
    }
    if(!id||!*id)return {};
    if(auto cached=index->last.lock();cached&&cached->id==id)return cached;
    for(auto record:index->data["records"].as<JsonArrayConst>()){
        if(record["id"]!=id)continue;
        auto group=std::make_shared<AirlineAlliance>();
        group->id=id;group->name=record["name"].as<std::string>();
        if(group->name.empty())return {};
        group->description_de=record["description_de"].as<std::string>();
        group->description_en=record["description_en"].as<std::string>();
        group->wikipedia_de=record["wikipedia_de"].as<std::string>();
        group->wikipedia_en=record["wikipedia_en"].as<std::string>();
        if(const char* logo=record["logo"].as<const char*>())group->logo=decode_catalog_logo(logo);
        for(auto member:memberships){
            if(member["alliance_id"]!=id)continue;
            AllianceMember entry{member["airline_id"].as<std::string>(),member["name"].as<std::string>(),member["icao"].as<std::string>()};
            if(!key_ok("airlines",entry.id))continue;
            if(entry.name.empty()){
                const auto row=lookup("airlines",entry.id);
                detail::BudgetAllocator budget(24576,true);
                JsonDocument airline(&budget);
                if(row.status!=ReadStatus::ok||!detail::parse(airline,row.data))continue;
                entry.name=airline["airline_name"].as<std::string>();entry.icao=airline["icao"].as<std::string>();
            }
            group->members.push_back(std::move(entry));
        }
        std::sort(group->members.begin(),group->members.end(),[](const auto& a,const auto& b){
            return a.name==b.name?a.id<b.id:a.name<b.name;
        });
        index->last=group;
        return group;
    }
    return {};
}
Blob CatalogLibrary::registration(const std::string& value) {
    std::string key;
    for(unsigned char c:value){if(c=='-'||c==' '||c=='\t')continue;if(c>='a'&&c<='z')c-=32;key.push_back(char(c));}
    return lookup("registrations",key);
}
bool CatalogLibrary::unambiguous_airline_icao(const std::string& code){
    const auto index=[](const std::string& s)->int{if(s.size()!=3||s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ")!=std::string::npos)return -1;return (s[0]-'A')*676+(s[1]-'A')*26+s[2]-'A';};
    const int wanted=index(code);if(wanted<0||manifest_.empty())return false;
    if(!airline_counts_){
#if defined(ARDUINO_ARCH_ESP32)
        auto* raw=static_cast<std::uint8_t*>(heap_caps_calloc(26*26*26,1,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
#else
        auto* raw=static_cast<std::uint8_t*>(std::calloc(26*26*26,1));
#endif
        if(!raw)return false;std::shared_ptr<std::uint8_t> counts(raw,[](std::uint8_t* p){std::free(p);});
        detail::BudgetAllocator budget(32768,true);JsonDocument manifest(&budget),row(&budget);
        if(!detail::parse(manifest,manifest_))return false;const auto meta=manifest["tables"]["airlines"];
        auto input=files_.open(meta["data"]["path"].as<std::string>());if(!input)return false;
        std::array<char,1024> buffer{};std::string line;unsigned rows=0;
        for(;;){const int n=input->read(buffer.data(),buffer.size());if(n<0)return false;if(!n)break;
            for(int i=0;i<n;++i){if(buffer[i]!='\n'){line+=buffer[i];if(line.size()>row_limit)return false;continue;}
                row.clear();if(!detail::parse(row,line))return false;line.clear();++rows;
                const auto value=row["icao"].as<std::string>();if(value.empty())continue;const int at=index(value);if(at<0)return false;if(raw[at]<2)++raw[at];
            }
        }
        if(!line.empty()||rows!=meta["entries"].as<unsigned>())return false;airline_counts_=std::move(counts);
    }
    return airline_counts_.get()[wanted]==1;
}
void CatalogResolver::refresh(bool storage_ready) {
    const auto active=storage_ready?installed_manifest(files_,"catalog"):Blob{ReadStatus::missing,{}};
    ready_=active.status==ReadStatus::ok;
    if(!ready_||active.data!=manifest_){cache_.clear();library_.invalidate();manifest_=ready_?active.data:std::string{};}
}
std::size_t CatalogResolver::cached_bytes()const{
    std::size_t bytes=0;
    for(const auto& entry:cache_){
        const auto& value=*entry.second;
        bytes+=sizeof(CatalogIdentity)+sizeof(entry)+64+entry.first.capacity()+1;
        for(const auto* text:{&value.version,&value.airline_id,&value.airline_name,&value.airline_icao,&value.flight_airline_name,&value.aircraft_name,&value.master_name,&value.livery_filename,&value.radar_symbol,&value.aircraft_type,&value.engine_type,&value.wake_turbulence_category,&value.special_name,&value.special_short_name,&value.special_description,&value.special_summary})bytes+=text->capacity()+1;
        bytes+=value.special_categories.capacity()*sizeof(std::string);
        bytes+=value.radar_points.capacity()*sizeof(std::pair<short,short>);
        for(const auto& category:value.special_categories)bytes+=category.capacity()+1;
    }
    return bytes;
}
void CatalogResolver::enrich(Aircraft& aircraft) {
    aircraft.catalog.reset();if(!ready_)return;
    if(aircraft.ogn_only()){
        if(aircraft.type_icao.empty())return;
        Aircraft type_only;type_only.type_icao=aircraft.type_icao;
        enrich(type_only);aircraft.catalog=std::move(type_only.catalog);return;
    }
    // Raw ICAO/IATA evidence forms part of the key: a provider correction must
    // not reuse the identity of an earlier observation of this registration.
    const auto flight_prefix=callsign_airline_hint(aircraft);
    const auto key=aircraft.registration+"|"+aircraft.type_icao+"|"+aircraft.airline_icao+"|"+aircraft.airline_icao_hint+"|"+aircraft.airline_iata+"|"+flight_prefix;
    const auto cached=cache_.find(key);if(cached!=cache_.end()){aircraft.catalog=cached->second;return;}
    auto identity=detail::try_make_psram_shared<CatalogIdentity>();
    if(!identity)return; // Catalog metadata is optional; low memory must not reboot the device.
    detail::BudgetAllocator allocator(24576,true);JsonDocument row(&allocator);
    // The provider helper uppercases codes. Catalog names, stable named IDs
    // and source filenames are case-sensitive and must retain their spelling.
    auto text=[](JsonVariantConst value,std::size_t limit){
        if(!value.is<const char*>())return std::string{};
        auto out=value.as<std::string>();return out.size()<=limit?out:std::string{};
    };
    bool error=false;
    auto read=[&](const Blob& blob){row.clear();if(blob.status==ReadStatus::error){error=true;return false;}
        return blob.status==ReadStatus::ok&&detail::parse(row,blob.data);};
    if(read(library_.lookup("aircraft",aircraft.type_icao))){
        identity->role=service_role(row["service_role"]|"");
        const auto outline=row["radar_shape"];
        if(!outline.isNull()){
            bool valid=outline.is<JsonArrayConst>()&&outline.size()>=3&&outline.size()<=32;
            if(valid)for(const auto point:outline.as<JsonArrayConst>()){
                if(!point.is<JsonArrayConst>()||point.size()!=2||!point[0].is<int>()||!point[1].is<int>()||
                   point[0].as<int>() < -100||point[0].as<int>() > 100||point[1].as<int>() < -100||point[1].as<int>() > 100){valid=false;break;}
                identity->radar_points.emplace_back(point[0].as<int>(),point[1].as<int>());
            }
            if(!valid)identity->radar_points.clear(); // Corrupt/unknown art falls back, preserving catalog metadata.
        }
        identity->aircraft_name=text(row["planeslate_name"],200);
        identity->master_name=text(row["livery_name"],200);
        identity->radar_assignment_present=!row["radar_symbol"].isUnbound();
        identity->radar_symbol=text(row["radar_symbol"],32);
        if(!valid_radar_symbol(identity->radar_symbol)){identity->radar_symbol.clear();error=true;}
        identity->aircraft_type=text(row["aircraft_type"],80);
        identity->engine_type=text(row["engine_type"],80);
        identity->wake_turbulence_category=text(row["wake_turbulence_category"],20);
    }
    std::string airline_id,registered_type;
    if(read(library_.registration(aircraft.registration))){
        registered_type=text(row["type"],4);
        const auto role=service_role(row["service_role"]|"");
        if(role!=ServiceRole::unknown)identity->role=role;
        airline_id=text(row["airline"],86);
        const auto special=row["special"];
        identity->special_name=text(special["name"],480);
        identity->special_short_name=text(special["short_name"],160);
        identity->special_description=text(special["description"],4800);
        identity->special_summary=text(special["short_description"],640);
        if(!identity->special_name.empty())for(const auto value:special["categories"].as<JsonArrayConst>()){
            const auto category=text(value,32);
            for(const auto* allowed:special_categories)if(category==allowed)identity->special_categories.push_back(category);
        }
        if(identity->special_categories.empty())identity->special_name.clear();
        // An explicit image only applies to the observed aircraft type. A
        // registration-to-Airline mapping remains useful after a type correction.
        if(row["type"]==aircraft.type_icao&&row["livery"]["type"]==aircraft.type_icao){
            const auto filename=text(row["livery"]["filename"],240);
            if(!filename.empty()&&filename.find_first_of("/\\:") == std::string::npos&&filename.front()!='.'&&
               filename.size()>4&&filename.substr(filename.size()-4)==".png")identity->livery_filename=filename;
        }
    }
    if(identity->role==ServiceRole::unknown&&!registered_type.empty()&&registered_type!=aircraft.type_icao&&
       read(library_.lookup("aircraft",registered_type)))identity->role=service_role(row["service_role"]|"");
    auto airline=[&](const std::string& id,bool registration,bool unique_alias=false){
        if(id.empty()||!read(library_.lookup("airlines",id)))return false;
        if(!registration&&!unique_alias&&row["icao_ambiguous"]==true)return false;
        const auto name=text(row["airline_name"],200);if(name.empty())return false;
        identity->airline_id=id;identity->airline_name=name;
        identity->airline_icao=text(row["icao"],3);identity->registration_airline=registration;
        identity->airline_unverified=!registration&&!unique_alias&&!row["icao_ambiguous"].is<bool>()&&
            !(identity->airline_icao==id&&library_.unambiguous_airline_icao(id));
        if(identity->airline_unverified)return false;
        const bool military=row["military"].is<bool>()&&row["military"].as<bool>();
        const bool corporate=row["corporate"].is<bool>()&&row["corporate"].as<bool>();
        if(military||corporate){
            const auto add_category=[&](const char* category){
                if(std::find(identity->special_categories.begin(),identity->special_categories.end(),category)==identity->special_categories.end())
                    identity->special_categories.push_back(category);
            };
            if(military)add_category("military");
            if(corporate)add_category("corporate");
            const auto defaults=row["special_text"];
            if(identity->special_name.empty())identity->special_name=text(defaults["display_name"],480);
            if(identity->special_short_name.empty())identity->special_short_name=text(defaults["short_name"],160);
            if(identity->special_description.empty())identity->special_description=text(defaults["description"],4800);
            if(identity->special_summary.empty())identity->special_summary=text(defaults["short_description"],640);
            if(identity->special_name.empty())identity->special_name=military?"Military Aircraft":"Corporate Aircraft";
            if(identity->special_short_name.empty())identity->special_short_name=military?"Military":"Corporate";
        }
        return true;
    };
    const auto observed=aircraft.airline_icao.empty()?aircraft.airline_icao_hint:aircraft.airline_icao;
    if(!airline(airline_id,true)&&!airline(observed,false)&&
       read(library_.lookup("aliases","IATA:"+aircraft.airline_iata))&&row["ids"].size()==1){
        const auto id=text(row["ids"][0],86);airline(id,false,true);
    }
    if(identity->registration_airline&&!identity->airline_unverified&&!identity->airline_icao.empty()&&
       !flight_prefix.empty()&&flight_prefix!=identity->airline_icao&&flight_prefix!=identity->airline_id){
        // An optional partner label must not invalidate the established operator.
        const auto partner=library_.lookup("airlines",flight_prefix);row.clear();
        if(partner.status==ReadStatus::ok&&detail::parse(row,partner.data)&&row["icao"]==flight_prefix&&
           (row["icao_ambiguous"].is<bool>()?row["icao_ambiguous"]==false:library_.unambiguous_airline_icao(flight_prefix)))
            identity->flight_airline_name=text(row["airline_name"],200);
    }
    if(error)return; // A damaged catalog must not replace the compiled fallback.
    identity->version=library_.version();
    if(cache_.size()>=cache_limit_)cache_.erase(cache_.begin());
    aircraft.catalog=identity;cache_[key]=std::move(identity);
    // Descriptions vary in length: entry count alone is not a memory budget.
    // Snapshots retain their shared metadata even when it leaves this cache.
    while(!cache_.empty()&&cached_bytes()>cache_limit_*512)cache_.erase(cache_.begin());
}
} // namespace planeslate
