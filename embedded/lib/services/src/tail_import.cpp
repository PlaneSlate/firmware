#include "planeslate/tail_import.hpp"
#include "planeslate/directory_files.hpp"
#include "planeslate/images.hpp"
#include "planeslate/airline_tail.hpp"
#include "planeslate/json_helpers.hpp"
#include <sys/stat.h>
#include <fcntl.h>
#include <cerrno>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#else
#include <unistd.h>
#endif
namespace planeslate {
void TailImport::abort(){if(file_>=0){::close(file_);file_=-1;}if(!airline_.empty())std::remove((root_+"/tail-logos/"+airline_+".pending.png").c_str());}
std::string TailImport::command(const std::string& wire,Millis now,bool mounted){
 JsonDocument d,reply;auto respond=[&](const char* error=nullptr){reply["ok"]=!error;if(error)reply["error"]=error;std::string raw;serializeJson(reply,raw);return raw;};
 if(wire.size()>10000||deserializeJson(d,wire)||!d.is<JsonObject>())return respond("Invalid tail request");reply["id"]=d["id"];const auto op=d["op"].as<std::string>();
 if(op=="tail-abort"){abort();return respond();}if(!mounted){abort();return respond("SD unavailable");}
 if(op=="tail-start"){
  if(active())return respond("Tail import already active");
  if(d.size()!=7||!d["airline"].is<const char*>()||!d["sha256"].is<const char*>()||!d["bytes"].is<unsigned>()||!d["width"].is<unsigned>()||!d["height"].is<unsigned>())return respond("Invalid tail metadata");
  airline_=d["airline"].as<std::string>();hash_=d["sha256"].as<std::string>();bytes_=d["bytes"];width_=d["width"];height_=d["height"];
  if(airline_.size()!=3||airline_.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ")!=std::string::npos||hash_.size()!=64||hash_.find_first_not_of("0123456789abcdef")!=std::string::npos||bytes_<57||bytes_>1024*1024||!width_||!height_||width_>2048||height_>2048){airline_.clear();return respond("Invalid tail metadata");}
  const auto directory=root_+"/tail-logos";struct stat st{};
  if(stat(directory.c_str(),&st)!=0){
#ifdef _WIN32
   if(_mkdir(directory.c_str())!=0)return respond("Cannot create tail directory");
#else
   if(mkdir(directory.c_str(),0775)!=0)return respond("Cannot create tail directory");
#endif
  }else if(!S_ISDIR(st.st_mode))return respond("Tail directory unavailable");
  DirectoryFiles root_files(root_);LiveryResult existing;
  if(load_airline_tail(root_files,airline_,existing)&&existing.hash==hash_){reply["skip"]=true;return respond();}
  file_=::open((directory+"/"+airline_+".pending.png").c_str(),O_WRONLY|O_CREAT|O_TRUNC
#ifdef _WIN32
   |O_BINARY
#endif
   ,0666);if(file_<0)return respond("Cannot stage tail");received_=0;touched_=now;reply["offset"]=0;return respond();
 }
 if(!active())return respond("No tail import active");touched_=now;
 if(op=="tail-chunk"){
  if(d.size()!=4||!d["offset"].is<unsigned>()||d["offset"].as<unsigned>()!=received_||!d["hex"].is<const char*>())return respond("Invalid tail offset");const auto hex=d["hex"].as<std::string>();
  if(hex.empty()||hex.size()>8192||hex.size()%2||hex.find_first_not_of("0123456789abcdef")!=std::string::npos||hex.size()/2>bytes_-received_)return respond("Invalid tail chunk");
  std::array<unsigned char,4096> data{};auto digit=[](char c){return c<='9'?c-'0':c-'a'+10;};for(unsigned i=0;i<hex.size();i+=2)data[i/2]=(digit(hex[i])<<4)|digit(hex[i+1]);
  unsigned at=0,total=hex.size()/2;while(at<total){const int n=::write(file_,data.data()+at,total-at);if(n<0&&errno==EINTR)continue;if(n<=0){abort();return respond("Tail write failed");}at+=n;}
  received_+=total;reply["offset"]=received_;return respond();
 }
 if(op!="tail-finish"||d.size()!=2||received_!=bytes_)return respond("Tail incomplete");
#ifdef _WIN32
 const bool synced=_commit(file_)==0;
#else
 const bool synced=fsync(file_)==0;
#endif
 const bool closed=::close(file_)==0;file_=-1;if(!synced||!closed){abort();return respond("Tail sync failed");}
 DirectoryFiles files(root_+"/tail-logos");LiveryResult asset;asset.status=LiveryStatus::exact;asset.path=airline_+".pending.png";asset.bytes=bytes_;asset.hash=hash_;asset.width=width_;asset.height=height_;
 if(!decode_png(files,asset,128,96,{},true)){abort();return respond("Tail PNG or checksum invalid");}
 JsonDocument meta;meta["schema"]=1;meta["airline"]=airline_;meta["path"]="tail-logos/"+airline_+".png";meta["width"]=width_;meta["height"]=height_;meta["bytes"]=bytes_;meta["sha256"]=hash_;std::string raw;serializeJson(meta,raw);
 if(!files.write_sync(airline_+".pending.json",raw)){abort();return respond("Tail metadata write failed");}
 const auto stem=root_+"/tail-logos/"+airline_;
 std::remove((stem+".png").c_str());if(std::rename((stem+".pending.png").c_str(),(stem+".png").c_str())!=0)return respond("Tail activation failed");
 std::remove((stem+".json").c_str());if(std::rename((stem+".pending.json").c_str(),(stem+".json").c_str())!=0)return respond("Tail metadata activation failed");
 changed_=true;return respond();
}
}
