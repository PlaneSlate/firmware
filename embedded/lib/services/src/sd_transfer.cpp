#include "planeslate/sd_transfer.hpp"
#include "planeslate/directory_files.hpp"
#include "planeslate/json_helpers.hpp"
#include "planeslate/catalog_library.hpp"
#include <sys/stat.h>
#include <cerrno>
#include <memory>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#else
#include <unistd.h>
#endif

namespace planeslate {
namespace {
bool digest_ok(const std::string& s) { return s.size()==64&&s.find_first_not_of("0123456789abcdef")==std::string::npos; }
bool version_ok(const std::string& s) { return !s.empty()&&s.size()<=48&&s.front()!='.'&&s.back()!='.'&&s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.")==std::string::npos; }
bool parents(const std::string& root,const std::string& path,std::string& checked) {
    for(auto at=path.find('/');at!=std::string::npos;at=path.find('/',at+1)) {
        auto name=root+"/"+path.substr(0,at);
        if(checked==name || (checked.size()>name.size() && checked.compare(0,name.size(),name)==0 && checked[name.size()]=='/'))continue;
        struct stat st{};
        if(stat(name.c_str(),&st)==0) { if(!S_ISDIR(st.st_mode))return false;continue; }
#ifdef _WIN32
        if(_mkdir(name.c_str())!=0)return false;
#else
        if(mkdir(name.c_str(),0700)!=0)return false;
#endif
    }
    checked=root+"/"+path.substr(0,path.rfind('/'));
    return true;
}
int hex(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;}
}
static Blob installed_record(Files& fs,const std::string& kind) {
    AtomicStore records(fs);
    if(kind=="library"||kind=="catalog"){
        auto content=records.load("usb-content",16384);
        if(content.status!=ReadStatus::missing){
            if(content.status!=ReadStatus::ok)return {ReadStatus::error,{}};
            detail::BudgetAllocator allocator(49152);JsonDocument doc(&allocator);
            if(!detail::parse(doc,content.data)||doc["schema"]!=1||!doc["sequence"].is<unsigned>()||!doc["sequence"].as<unsigned>()||
               !doc["version"].is<const char*>()||!version_ok(doc["version"].as<std::string>()))return {ReadStatus::error,{}};
            // A paired activation cannot fall back to just one old component.
            for(const char* name:{"library","catalog"}){
                const auto record=doc["components"][name];auto manual=fs.read(std::string(name)+"/manifest.json",4096);
                if(!record["base"].is<const char*>()||!digest_ok(record["base"].as<std::string>())||
                   !record["manifest"].is<const char*>()||manual.status==ReadStatus::error||record["base"].as<std::string>()!=sha256(manual.data))return {ReadStatus::error,{}};
            }
            std::string result;serializeJson(doc["components"][kind],result);return {ReadStatus::ok,result};
        }
    }
    auto legacy=records.load("usb-"+kind,8192);return {legacy.status,std::move(legacy.data)};
}
Blob installed_manifest(Files& fs,const std::string& kind) {
    auto manual=fs.read(kind+"/manifest.json",4096);
    auto saved=installed_record(fs,kind);
    if(saved.status==ReadStatus::missing)return manual;
    if(saved.status!=ReadStatus::ok)return {ReadStatus::error,{}};
    detail::BudgetAllocator allocator(24576);JsonDocument doc(&allocator);
    if(!detail::parse(doc,saved.data)||!doc["base"].is<const char*>()||!doc["manifest"].is<const char*>())return {ReadStatus::error,{}};
    // Copying a different manual full pack onto the SD overrides the USB generation.
    if(manual.status==ReadStatus::error)return manual;
    if(doc["base"].as<std::string>()!=sha256(manual.data))return manual;
    return {ReadStatus::ok,doc["manifest"].as<std::string>()};
}
static std::string resolve_livery_reference(Reader& input,unsigned count,const std::string& path,const std::string& digest,std::size_t bytes) {
    unsigned lo=0,hi=count;
    while(lo<hi){
        const auto mid=lo+(hi-lo)/2;
        std::array<char,1024> buffer{};
        if(!input.seek(std::size_t(mid)*buffer.size()))return {};
        std::size_t at=0;
        while(at<buffer.size()){int n=input.read(buffer.data()+at,buffer.size()-at);if(n<=0)return {};at+=n;}
        JsonDocument row;if(!detail::parse(row,std::string(buffer.data(),buffer.size())))return {};
        const auto target=row["path"].as<std::string>();
        if(target<path){lo=mid+1;continue;}
        if(target>path){hi=mid;continue;}
        const auto source=row["reuse"].as<std::string>();
        if(row["sha256"].as<std::string>()!=digest||!row["bytes"].is<unsigned>()||row["bytes"].as<unsigned>()!=bytes||
           !safe_relative_path(source)||source.compare(0,20,"library/generations/")!=0||source.size()<4||source.substr(source.size()-4)!=".png")return {};
        return source;
    }
    return path; // Newly downloaded images have no reuse entry.
}
std::string installed_livery_path(Files& fs,const std::string& path,const std::string& digest,std::size_t bytes) {
    auto saved=installed_record(fs,"library");
    if(saved.status==ReadStatus::missing)return path;
    if(saved.status!=ReadStatus::ok)return {};
    JsonDocument record,manifest;
    if(!detail::parse(record,saved.data))return {};
    if(record["reuse"].isUnbound())return path;
    auto active=installed_manifest(fs,"library");
    if(active.status!=ReadStatus::ok)return {};
    if(active.data!=record["manifest"].as<std::string>())return path;
    if(!detail::parse(manifest,active.data))return {};
    const auto prefix="library/generations/"+manifest["version"].as<std::string>()+"/";
    if(path.compare(0,prefix.size(),prefix)!=0)return {};
    const auto table=record["reuse"]["path"].as<std::string>();
    const auto count=record["reuse"]["files"].as<unsigned>();
    if(table!=prefix+"reuse.bin"||!count||count>100000)return {};
    auto input=fs.open(table);if(!input)return {};
    return resolve_livery_reference(*input,count,path,digest,bytes);
}
void SdTransfer::abort(){if(output_){std::fclose(output_);output_=nullptr;}if(reuse_output_){std::fclose(reuse_output_);reuse_output_=nullptr;}reuse_input_.reset();if(!temporary_.empty())std::remove(temporary_.c_str());if(!reuse_temporary_.empty())std::remove(reuse_temporary_.c_str());reuse_temporary_.clear();temporary_.clear();checked_parent_.clear();reuse_prefix_.clear();active_=false;staged_record_.clear();}
static bool content_library_valid(Files& fs,JsonVariantConst component,JsonDocument& manifest,const TransferProgressSink& progress){
    const auto prefix="library/generations/"+manifest["version"].as<std::string>()+"/";
    const auto path=manifest["index"]["path"].as<std::string>();
    if(!manifest["index"]["entries"].is<unsigned>()||manifest["index"]["entries"].as<unsigned>()>100000||
       !manifest["index"]["bytes"].is<unsigned>()||manifest["index"]["bytes"].as<unsigned>()>64u*1024*1024||
       !safe_relative_path(path)||path.compare(0,prefix.size(),prefix)!=0||
       !verify_file_sha256(fs,path,manifest["index"]["bytes"].as<unsigned>(),manifest["index"]["sha256"].as<std::string>()))return false;
    std::unique_ptr<Reader> reuse;
    unsigned reuse_count=0;
    if(!component["reuse"].isUnbound()){
        const auto table=component["reuse"]["path"].as<std::string>();reuse_count=component["reuse"]["files"].as<unsigned>();
        if(table!=prefix+"reuse.bin"||!reuse_count||reuse_count>100000||
           !verify_file_sha256(fs,table,std::size_t(reuse_count)*1024,component["reuse"]["sha256"].as<std::string>()))return false;
        reuse=fs.open(table);if(!reuse)return false;
    }
    auto input=fs.open(path);if(!input)return false;
    std::array<char,4096> buffer{};std::string line;unsigned count=0;
    auto consume=[&](){
        detail::BudgetAllocator allocator(8192);JsonDocument row(&allocator);
        if(line.empty()||++count>manifest["index"]["entries"].as<unsigned>()||!detail::parse(row,line))return false;
        auto image=row["path"].as<std::string>();const auto digest=row["sha256"].as<std::string>();
        if(!row["bytes"].is<unsigned>()||!row["width"].is<unsigned>()||!row["height"].is<unsigned>()||
           !row["bytes"].as<unsigned>()||row["bytes"].as<unsigned>()>4u*1024*1024||!digest_ok(digest)||
           !row["width"].as<unsigned>()||row["width"].as<unsigned>()>2048||!row["height"].as<unsigned>()||row["height"].as<unsigned>()>2048||
           !safe_relative_path(image)||image.compare(0,prefix.size(),prefix)!=0||image.size()<4||image.substr(image.size()-4)!=".png")return false;
        if(reuse)image=resolve_livery_reference(*reuse,reuse_count,image,digest,row["bytes"].as<unsigned>());
        if(image.empty()||!verify_file_sha256(fs,image,row["bytes"].as<unsigned>(),digest))return false;
        auto png=fs.open(image);std::array<unsigned char,24> header{};std::size_t at=0;
        while(at<header.size()){const int n=png?png->read(reinterpret_cast<char*>(header.data()+at),header.size()-at):-1;if(n<=0)return false;at+=n;}
        constexpr unsigned char magic[]={137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82};
        auto dimension=[&](unsigned offset){return (std::uint32_t(header[offset])<<24)|(std::uint32_t(header[offset+1])<<16)|(std::uint32_t(header[offset+2])<<8)|header[offset+3];};
        const bool valid=std::equal(std::begin(magic),std::end(magic),header.begin())&&dimension(16)==row["width"].as<unsigned>()&&dimension(20)==row["height"].as<unsigned>();
        if(valid&&progress)progress({TransferPhase::verifying,0,0,count,manifest["index"]["entries"].as<unsigned>()});return valid;
    };
    for(;;){const int n=input->read(buffer.data(),buffer.size());if(n<0)return false;if(!n)break;
        for(int i=0;i<n;++i){if(buffer[i]=='\n'){if(!consume())return false;line.clear();}else{line+=buffer[i];if(line.size()>1024)return false;}}}
    return line.empty()&&count==manifest["index"]["entries"].as<unsigned>();
}
bool SdTransfer::activate_content(SdTransfer& catalog,const std::string& version,unsigned sequence,const std::string& airport_variant){
    if(!stage_only_||!catalog.stage_only_||root_!=catalog.root_||active_||catalog.active_||kind_!="library"||catalog.kind_!="catalog"||
       staged_record_.empty()||catalog.staged_record_.empty()||!version_ok(version)||!sequence)return false;
    DirectoryFiles fs(root_);AtomicStore records(fs);auto previous=records.load("usb-content",16384);
    detail::BudgetAllocator allocator(65536);JsonDocument record(&allocator),library(&allocator),data(&allocator),old(&allocator);
    if(!detail::parse(library,staged_record_)||!detail::parse(data,catalog.staged_record_))return false;
    record["schema"]=1;record["version"]=version;record["sequence"]=sequence;
    record["components"]["library"]=library.as<JsonObject>();record["components"]["catalog"]=data.as<JsonObject>();
    std::string encoded;serializeJson(record,encoded);
    if(previous.status==ReadStatus::error)return false;
    if(previous.status==ReadStatus::ok){
        if(!detail::parse(old,previous.data)||!old["sequence"].is<unsigned>())return false;
        if(sequence==old["sequence"].as<unsigned>()){
            if(encoded!=previous.data)return false;
            staged_record_.clear();catalog.staged_record_.clear();return true;
        }
        if(sequence<old["sequence"].as<unsigned>()||old["version"]==version)return false;
    }
    for(const char* name:{"library","catalog"}){
        const auto component=record["components"][name];auto manual=fs.read(std::string(name)+"/manifest.json",4096);
        if(manual.status==ReadStatus::error||component["base"].as<std::string>()!=sha256(manual.data))return false;
        const auto raw=component["manifest"].as<std::string>();JsonDocument manifest;
        if(!detail::parse(manifest,raw))return false;
        if(std::string(name)=="catalog"){if(!manifest["airport_map_variant"].isUnbound()&&manifest["airport_map_variant"].as<std::string>()!=airport_variant)return false;if(!validate_catalog_manifest(fs,raw,true))return false;}
        else if(!content_library_valid(fs,component,manifest,progress_))return false;
    }
    if(progress_)progress_({TransferPhase::activating});
    if(!records.save("usb-content",encoded,16384))return false;
    staged_record_.clear();catalog.staged_record_.clear();return true;
}
void SdTransfer::tick(Millis now,bool mounted){
    // Paired content streams have an outer download/activity deadline. A long
    // catalog hash/validation must not expire the other staged component.
    if(active_&&(!mounted||(!stage_only_&&now-touched_>60000)))abort();
}
bool SdTransfer::complete_file(){
    const auto line=target_+"\t"+std::to_string(bytes_)+"\t"+expected_hash_+"\n";
    plan_.process(line.begin(),line.end());++files_;return true;
}
bool SdTransfer::write_binary(
    const char* data,
    std::size_t size,
    Millis now,
    bool mounted
){
    binary_error_.clear();
    tick(now,mounted);
    touched_=now;

    if(!mounted||!active_||!output_||!data||!size){
        binary_error_=!mounted?"SD card unavailable":!active_?"SD transfer expired or inactive":!output_?"SD output is not open":"Invalid SD data";
        return false;
    }

    if(offset_>bytes_||size>bytes_-offset_){binary_error_="SD file size exceeded";return false;}

    const auto at=transfer_clock();
    const auto written=std::fwrite(data,1,size,output_);
    profile_.write_us+=transfer_clock()-at;++profile_.writes;profile_.bytes+=written;
    if(written!=size){
        binary_error_="SD write failed (errno "+std::to_string(errno)+")";
        abort();
        return false;
    }

    offset_+=size;
    return true;
}
std::string SdTransfer::command(const std::string& wire,Millis now,bool mounted){
    detail::BudgetAllocator allocator(32768);JsonDocument request(&allocator), reply;
    auto respond=[&](const char* error=nullptr){reply["ok"]=error==nullptr;if(error)reply["error"]=error;std::string s;serializeJson(reply,s);return s;};
    if(wire.size()>10000||!detail::parse(request,wire))return respond("Invalid USB request");
    reply["id"]=request["id"];const auto op=request["op"].as<std::string>();
    tick(now,mounted);DirectoryFiles fs(root_);touched_=now;
    if(op=="info"){
        reply["protocol"]=1;reply["sd"]=mounted;reply["active"]=active_;reply["chunk_bytes"]=4096;
        const auto library=installed_manifest(fs,"library"),catalog=installed_manifest(fs,"catalog");
        AtomicStore records(fs);const auto common=records.load("usb-content",16384);
        reply["content_ready"]=mounted&&library.status!=ReadStatus::error&&catalog.status!=ReadStatus::error;
        reply["content_first_install"]=mounted&&common.status==ReadStatus::missing&&
            library.status==ReadStatus::missing&&catalog.status==ReadStatus::missing&&
            records.load("usb-library",8192).status==ReadStatus::missing&&records.load("usb-catalog",8192).status==ReadStatus::missing;
        if(common.status!=ReadStatus::missing){
            JsonDocument content;
            if(common.status!=ReadStatus::ok||!detail::parse(content,common.data)||
               library.status!=ReadStatus::ok||catalog.status!=ReadStatus::ok)reply["content_ready"]=false;
            else{reply["content_version"]=content["version"];reply["content_sequence"]=content["sequence"];}
        }
        for(const char* kind:{"library","maps","catalog"}){auto raw=installed_manifest(fs,kind);JsonDocument manifest;if(raw.status==ReadStatus::ok&&!deserializeJson(manifest,raw.data)){
            reply[kind]=manifest["version"];reply[std::string(kind)+"_sequence"]=manifest["sequence"].as<unsigned>();if(std::string(kind)=="library")reply["library_manifest_sha256"]=sha256(raw.data);
        }}
        return respond();
    }
    if(op=="abort"){abort();return respond();}
    if(!mounted)return respond("SD not mounted");
    if(op=="start"){
        if(active_)return respond("Transfer already active");
        kind_=request["kind"].as<std::string>();version_=request["version"].as<std::string>();
        plan_hash_=request["plan_sha256"].as<std::string>();manifest_hash_=request["manifest_sha256"].as<std::string>();
        if((kind_!="library"&&kind_!="maps"&&kind_!="catalog")||!version_ok(version_)||!digest_ok(plan_hash_)||!digest_ok(manifest_hash_)||!request["files"].is<unsigned>()||request["files"].as<unsigned>()==0||request["files"].as<unsigned>()>100001||(kind_=="catalog"&&(request["files"].as<unsigned>()<8||request["files"].as<unsigned>()>10)))return respond("Invalid package plan");
        if(!stage_only_&&(kind_=="library"||kind_=="catalog")){
            AtomicStore records(fs);if(records.load("usb-content",16384).status!=ReadStatus::missing)return respond("Use a shared content update");
        }
        if(stage_only_&&(kind_=="library"||kind_=="catalog")){
            auto installed=installed_manifest(fs,kind_);JsonDocument previous;
            if(installed.status==ReadStatus::error)return respond("Cannot read active content");
            if(installed.status==ReadStatus::ok&&!deserializeJson(previous,installed.data)&&previous["version"]==version_&&sha256(installed.data)!=manifest_hash_)
                return respond("Active component version is immutable");
        }
        staged_record_.clear();
        reuse_prefix_.clear();reuse_last_.clear();reused_files_=0;reuse_hash_.init();reuse_input_.reset();reuse_input_files_=0;
        if(request["format"]=="planeslate-update-v2"){
            const auto base=request["base_version"].as<std::string>();
            auto installed=installed_manifest(fs,"library");JsonDocument manifest;
            if(kind_!="library"||!version_ok(base)||base==version_||installed.status!=ReadStatus::ok||
               !detail::parse(manifest,installed.data)||manifest["version"]!=base||
               sha256(installed.data)!=request["base_manifest_sha256"].as<std::string>())return respond("Delta baseline does not match installed library");
            reuse_prefix_="library/generations/"+base+"/";
            auto saved=installed_record(fs,"library");JsonDocument previous;
            if(saved.status==ReadStatus::ok&&detail::parse(previous,saved.data)&&previous["manifest"].as<std::string>()==installed.data&&!previous["reuse"].isUnbound()){
                const auto table=previous["reuse"]["path"].as<std::string>();
                reuse_input_files_=previous["reuse"]["files"].as<unsigned>();
                if(table!=reuse_prefix_+"reuse.bin"||!reuse_input_files_||reuse_input_files_>100000||
                   !verify_file_sha256(fs,table,std::size_t(reuse_input_files_)*1024,previous["reuse"]["sha256"].as<std::string>()))return respond("Invalid baseline reuse table");
                reuse_input_=fs.open(table);if(!reuse_input_)return respond("Cannot read baseline reuse table");
            }
        }
        checked_parent_.clear();prefix_=kind_+"/generations/"+version_+"/";expected_files_=request["files"];files_=0;plan_.init();active_=true;return respond();
    }
    if(!active_)return respond("Start a transfer first");
    if(op=="reuse"){
        const auto source=request["reuse"].as<std::string>(),target=request["path"].as<std::string>();
        if(reuse_prefix_.empty()||!safe_relative_path(source)||source.compare(0,reuse_prefix_.size(),reuse_prefix_)!=0||
           source.size()<4||source.substr(source.size()-4)!=".png"||target.size()<4||target.substr(target.size()-4)!=".png"||
           !request["bytes"].is<unsigned>()||!request["bytes"].as<unsigned>()||request["bytes"].as<unsigned>()>4u*1024*1024)return respond("Invalid local reuse reference");
        if(output_||files_>=expected_files_||!safe_relative_path(target)||target.compare(0,prefix_.size(),prefix_)!=0||
           (!reuse_last_.empty()&&target<=reuse_last_))return respond("Invalid reuse ordering");
        target_=target;bytes_=request["bytes"];expected_hash_=request["sha256"].as<std::string>();
        if(!digest_ok(expected_hash_))return respond("Invalid reuse checksum");
        const auto resolved=reuse_input_?resolve_livery_reference(*reuse_input_,reuse_input_files_,source,expected_hash_,bytes_):source;
        const auto verify=transfer_clock();
        if(resolved.empty()||!verify_file_sha256(fs,resolved,bytes_,expected_hash_)){abort();return respond("Local reuse checksum mismatch");}
        profile_.verify_us+=transfer_clock()-verify;
        // One sorted fixed-record table: no per-image copies, directories or writes.
        if(!reuse_output_){
            if(!parents(root_,prefix_+"reuse.bin",checked_parent_))return respond("Cannot create reuse directory");
            reuse_temporary_=root_+"/"+prefix_+"reuse.bin.upload";
            reuse_output_=std::fopen(reuse_temporary_.c_str(),"wb");
            if(!reuse_output_)return respond("Cannot write reuse table");
        }
        JsonDocument row;row["path"]=target;row["reuse"]=resolved;row["bytes"]=bytes_;row["sha256"]=expected_hash_;
        std::string encoded;serializeJson(row,encoded);
        if(encoded.size()>1023){abort();return respond("Reuse reference too long");}
        encoded.resize(1024,' ');
        if(std::fwrite(encoded.data(),1,encoded.size(),reuse_output_)!=encoded.size()){abort();return respond("Cannot write reuse table");}
        reuse_hash_.process(encoded.begin(),encoded.end());reuse_last_=target;++reused_files_;
        complete_file();return respond();
    }
    if(op=="put"){
        const auto boundary=transfer_clock();
        if(output_||files_>=expected_files_)return respond("Unexpected file");
        target_=request["path"].as<std::string>();expected_hash_=request["sha256"].as<std::string>();
        if(!safe_relative_path(target_)||target_.compare(0,prefix_.size(),prefix_)!=0||!digest_ok(expected_hash_)||!request["bytes"].is<unsigned>()||request["bytes"].as<unsigned>()>64u*1024*1024)return respond("Invalid file");
        bytes_=request["bytes"];offset_=0;struct stat st{};
        if(stat((root_+"/"+target_).c_str(),&st)==0){
            if(!verify_file_sha256(fs,target_,bytes_,expected_hash_))return respond("Immutable generation differs; use a new version");
            complete_file();reply["skip"]=true;return respond();
        }
        if(!parents(root_,target_,checked_parent_)){checked_parent_.clear();return respond("Cannot create SD directory");}
        temporary_=root_+"/"+target_+".upload";output_=std::fopen(temporary_.c_str(),"wb");
        if(!output_)return respond("Cannot write SD; check free space");
        profile_.boundary_us+=transfer_clock()-boundary;reply["skip"]=false;return respond();
    }
    if(op=="chunk"){
        if(!output_||!request["offset"].is<unsigned>()||request["offset"].as<unsigned>()!=offset_)return respond("Invalid file offset");
        const auto data=request["hex"].as<std::string>();
        if(data.empty()||data.size()>8192||data.size()%2||offset_+data.size()/2>bytes_)return respond("Invalid chunk size");
        std::array<unsigned char,4096> decoded{};
        for(std::size_t i=0;i<data.size();i+=2){int a=hex(data[i]),b=hex(data[i+1]);if(a<0||b<0)return respond("Invalid chunk encoding");decoded[i/2]=(a<<4)|b;}
        if(std::fwrite(decoded.data(),1,data.size()/2,output_)!=data.size()/2){abort();return respond("SD write failed");}
        offset_+=data.size()/2;reply["offset"]=offset_;return respond();
    }
    if(op=="finish"){
        if(progress_)progress_({TransferPhase::verifying,offset_,bytes_,files_,expected_files_});
        const auto sync=transfer_clock();
        if(!output_||offset_!=bytes_)return respond("File incomplete");
        auto at=transfer_clock();bool ok=std::fflush(output_)==0;
        profile_.flush_us+=transfer_clock()-at;at=transfer_clock();
#ifdef _WIN32
        if(ok)ok=_commit(_fileno(output_))==0;
#else
        if(ok)ok=fsync(fileno(output_))==0;
#endif
        profile_.fsync_us+=transfer_clock()-at;
        ok=std::fclose(output_)==0&&ok;output_=nullptr;
        profile_.sync_us+=transfer_clock()-sync;const auto verify=transfer_clock();
        if(!ok){abort();return respond("SD file flush or sync failed");}
        const bool verified=verify_file_sha256(fs,target_+".upload",bytes_,expected_hash_);
        profile_.verify_us+=transfer_clock()-verify;++profile_.files;
        if(!verified){abort();return respond("SD checksum verification failed");}
        at=transfer_clock();
        if(std::rename(temporary_.c_str(),(root_+"/"+target_).c_str())!=0){abort();return respond("Cannot publish verified file");}
        profile_.boundary_us+=transfer_clock()-at;
        temporary_.clear();complete_file();return respond();
    }
    if(op=="activate"){
        if(output_||files_!=expected_files_)return respond("Package incomplete");
        auto hash=plan_;hash.finish();if(picosha2::get_hash_hex_string(hash)!=plan_hash_)return respond("Package plan checksum mismatch");
        const auto raw=request["manifest"].as<std::string>();JsonDocument manifest;
        if(raw.size()>4096||sha256(raw)!=manifest_hash_||deserializeJson(manifest,raw)||manifest["schema"]!=1||manifest["version"].as<std::string>()!=version_)return respond("Invalid manifest");
        if(kind_=="library"){
            auto path=manifest["index"]["path"].as<std::string>();
            if(!safe_relative_path(path)||path.compare(0,prefix_.size(),prefix_)!=0||!verify_file_sha256(fs,path,manifest["index"]["bytes"].as<unsigned>(),manifest["index"]["sha256"].as<std::string>()))return respond("Invalid livery index");
        }else if(kind_=="catalog"){
            std::string error;
            if(files_!=8u+(manifest["places"].isUnbound()?0u:1u)+(manifest["airports"].isUnbound()?0u:1u))return respond("Catalog plan differs from manifest");
            if(!validate_catalog_manifest(fs,raw,true,&error))return respond(error.c_str());
        }else if(!manifest["tiles"].is<unsigned>()||manifest["tiles"].as<unsigned>()*2!=files_||manifest["attribution"].as<std::string>().empty())return respond("Invalid map manifest");
        auto manual=fs.read(kind_+"/manifest.json",4096);if(manual.status==ReadStatus::error)return respond("Cannot read previous manifest");
        JsonDocument record;record["base"]=sha256(manual.data);record["manifest"]=raw;
        if(reused_files_){
            bool ok=reuse_output_&&std::fflush(reuse_output_)==0;
#ifdef _WIN32
            if(ok)ok=_commit(_fileno(reuse_output_))==0;
#else
            if(ok)ok=fsync(fileno(reuse_output_))==0;
#endif
            if(reuse_output_){ok=std::fclose(reuse_output_)==0&&ok;reuse_output_=nullptr;}
            auto hash=reuse_hash_;hash.finish();const auto digest=picosha2::get_hash_hex_string(hash);
            if(!ok||!verify_file_sha256(fs,prefix_+"reuse.bin.upload",std::size_t(reused_files_)*1024,digest)||
               std::rename(reuse_temporary_.c_str(),(root_+"/"+prefix_+"reuse.bin").c_str())!=0){abort();return respond("Cannot publish reuse table");}
            reuse_temporary_.clear();record["reuse"]["path"]=prefix_+"reuse.bin";record["reuse"]["files"]=reused_files_;record["reuse"]["sha256"]=digest;
        }
        std::string encoded;serializeJson(record,encoded);
        if(stage_only_)staged_record_=encoded;
        else{AtomicStore records(fs);if(!records.save("usb-"+kind_,encoded,8192))return respond("Cannot activate package");}
        checked_parent_.clear();reuse_input_.reset();active_=false;reply["version"]=version_;return respond();
    }
    return respond("Unknown USB command");
}
}
