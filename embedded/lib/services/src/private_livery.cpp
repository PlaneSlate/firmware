#include "planeslate/private_livery.hpp"
#include "planeslate/directory_files.hpp"
#include "planeslate/images.hpp"
#include <ArduinoJson.h>
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#else
#include <unistd.h>
#endif
namespace planeslate {
namespace {
bool directory(const std::string& path){struct stat st{};if(stat(path.c_str(),&st)==0)return S_ISDIR(st.st_mode);
#ifdef _WIN32
    return _mkdir(path.c_str())==0;
#else
    return mkdir(path.c_str(),0775)==0;
#endif
}
bool exists(const std::string& path){struct stat st{};return stat(path.c_str(),&st)==0;}
}
void PrivateLiveryImport::abort(){if(file_>=0){::close(file_);file_=-1;}if(!filename_.empty())std::remove((root_+"/custom/liveries/"+filename_+".upload").c_str());}
std::string PrivateLiveryImport::command(const std::string& wire,Millis now,bool mounted){
    JsonDocument d,reply;auto respond=[&](const char* error=nullptr){reply["ok"]=!error;if(error)reply["error"]=error;std::string out;serializeJson(reply,out);return out;};
    if(wire.size()>8192||deserializeJson(d,wire)||!d.is<JsonObject>())return respond("Invalid private livery request");
    const auto op=d["op"].as<std::string>();reply["id"]=d["id"];tick(now,mounted);
    if(op=="private-abort"){abort();return respond();}
    if(!mounted){abort();return respond("SD card unavailable");}
    if(op=="private-start"){
        if(active())return respond("A private livery upload is already running");
        if(d.size()!=9||!d["type"].is<const char*>()||!d["registration"].is<const char*>()||!d["sha256"].is<const char*>()||
           !d["bytes"].is<unsigned>()||!d["width"].is<unsigned>()||!d["height"].is<unsigned>()||!d["replace"].is<bool>())return respond("Invalid private livery metadata");
        auto type=d["type"].as<std::string>();for(char& c:type)if(c>='a'&&c<='z')c=char(c-'a'+'A');
        const auto name=private_livery_filename(type,d["registration"].as<std::string>());
        const auto hash=d["sha256"].as<std::string>();const unsigned bytes=d["bytes"],width=d["width"],height=d["height"];
        if(name.empty()||!known_type_||!known_type_(type))return respond("Choose an aircraft type from the ICAO list");
        if(hash.size()!=64||hash.find_first_not_of("0123456789abcdef")!=std::string::npos||bytes<45||bytes>4*1024*1024||!width||!height||width>2048||height>2048)return respond("Invalid PNG dimensions or size");
        if(!directory(root_+"/custom")||!directory(root_+"/custom/liveries"))return respond("Cannot create private livery folder");
        const auto target=root_+"/custom/liveries/"+name;
        // Recover an interrupted replacement before offering a new one.
        if(!exists(target)&&exists(target+".previous")&&std::rename((target+".previous").c_str(),target.c_str())!=0)return respond("Cannot recover previous private livery");
        if(exists(target)&&!d["replace"].as<bool>())return respond("Private livery already exists. Select Replace existing livery");
        filename_=name;hash_=hash;bytes_=bytes;width_=width;height_=height;replace_=d["replace"];received_=0;touched_=now;
        file_=::open((target+".upload").c_str(),O_WRONLY|O_CREAT|O_TRUNC
#ifdef _WIN32
           |O_BINARY
#endif
           ,0666);
        if(file_<0)return respond("Cannot write private livery. Check SD card space");
        reply["filename"]=filename_;reply["offset"]=0;return respond();
    }
    if(!active())return respond("Private livery upload expired");touched_=now;
    if(op=="private-chunk"){
        if(d.size()!=4||!d["offset"].is<unsigned>()||d["offset"].as<unsigned>()!=received_||!d["hex"].is<const char*>())return respond("Invalid private livery offset");
        const auto hex=d["hex"].as<std::string>();
        if(hex.empty()||hex.size()>6144||hex.size()%2||hex.find_first_not_of("0123456789abcdef")!=std::string::npos||hex.size()/2>bytes_-received_)return respond("Invalid private livery chunk");
        std::array<unsigned char,1024> data{};auto digit=[](char c){return c<='9'?c-'0':c-'a'+10;};
        for(unsigned at=0;at<hex.size()/2;){const unsigned n=std::min<unsigned>(data.size(),hex.size()/2-at);
            for(unsigned i=0;i<n;++i)data[i]=(digit(hex[(at+i)*2])<<4)|digit(hex[(at+i)*2+1]);
            unsigned written=0;while(written<n){const int count=::write(file_,data.data()+written,n-written);if(count<0&&errno==EINTR)continue;if(count<=0){abort();return respond("Private livery write failed");}written+=count;}
            at+=n;received_+=n;
        }
        reply["offset"]=received_;return respond();
    }
    if(op!="private-finish"||d.size()!=2||received_!=bytes_)return respond("Private livery upload incomplete");
#ifdef _WIN32
    const bool synced=_commit(file_)==0;
#else
    const bool synced=fsync(file_)==0;
#endif
    const bool closed=::close(file_)==0;file_=-1;if(!synced||!closed){abort();return respond("Private livery sync failed");}
    DirectoryFiles files(root_);LiveryResult asset;asset.status=LiveryStatus::exact;asset.path="custom/liveries/"+filename_+".upload";asset.width=width_;asset.height=height_;asset.bytes=bytes_;asset.hash=hash_;
    auto image=decode_png(files,asset,128,128);bool visible=false;
    if(image)for(unsigned i=0;i<image->width*image->height&&!visible;++i)visible=(image->pixels[i]&255)>0;
    if(!image){abort();return respond("Cannot verify PNG. Use a smaller valid PNG");}
    if(!visible){abort();return respond("The PNG contains no visible artwork");}
    const auto target=root_+"/custom/liveries/"+filename_;const bool replacing=exists(target);
    if(replacing&&!replace_){abort();return respond("Private livery already exists. Select Replace existing livery");}
    if(replacing){
        if(std::remove((target+".previous").c_str())!=0&&errno!=ENOENT){abort();return respond("Cannot preserve previous private livery");}
        if(std::rename(target.c_str(),(target+".previous").c_str())!=0){abort();return respond("Cannot preserve previous private livery");}
    }
    if(std::rename((target+".upload").c_str(),target.c_str())!=0){
        if(replacing)std::rename((target+".previous").c_str(),target.c_str());abort();return respond("Private livery activation failed");
    }
    if(replacing)std::remove((target+".previous").c_str());
    changed_=true;reply["filename"]=filename_;reply["replaced"]=replacing;return respond();
}
}
