#include "planeslate/aircraft_details.hpp"
#include "planeslate/directory_files.hpp"
#include "planeslate/live_data.hpp"
#include <iostream>
#include <cstdlib>
using namespace planeslate;
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<"Failed line "<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
class MemoryFiles final:public Files {
public:
    std::map<std::string,std::string> files;unsigned writes=0;
    Blob read(const std::string& name,std::size_t limit)override{auto it=files.find(name);if(it==files.end())return {};return it->second.size()<=limit?Blob{ReadStatus::ok,it->second}:Blob{ReadStatus::error,{}};}
    std::unique_ptr<Reader> open(const std::string&)override{return {};}
    bool write_sync(const std::string& name,const std::string& text)override{files[name]=text;++writes;return true;}
    bool remove(const std::string& name)override{files.erase(name);return true;}
    bool list(std::vector<std::string>& names)override{for(const auto& row:files)names.push_back(row.first);return true;}
};
#include "aircraft_detail_service_cases.hpp"
#include "statistics_preview_cache_cases.hpp"
int main(int argc,char** argv){CHECK(argc==2);aircraft_detail_service_cases(argv[1]);statistics_preview_cache_cases(argv[1]);std::cout<<checks<<" detail checks passed; pool="<<sizeof(TrailStorage)<<" bytes; measurement="<<sizeof(AircraftTrail::Measurement)<<" bytes\n";}
