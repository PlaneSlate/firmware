#include "planeslate/livery_update.hpp"
#include "planeslate/directory_files.hpp"
#include <filesystem>
#include <fstream>
#include <iostream>
int main(int argc,char** argv){
    if(argc==6&&std::string(argv[1])=="--lookup"){
        planeslate::DirectoryFiles files(argv[2]);planeslate::LiveryLibrary library(files);
        const auto result=library.lookup(argv[3],argv[4],std::string(argv[5])=="large"?planeslate::Layout::large:planeslate::Layout::compact);
        std::cout<<(result.status==planeslate::LiveryStatus::exact?"exact":"missing")<<" "<<result.version<<" "<<result.hash;return 0;
    }
    if(argc==3&&std::string(argv[1])=="--info"){
        planeslate::SdTransfer storage(argv[2]);std::cout<<storage.command("{\"op\":\"info\"}",1000,true);return 0;
    }
    if(argc!=5)return 2;
    std::filesystem::create_directories(argv[2]);
    planeslate::SdTransfer storage(argv[2]);
    const auto size=std::filesystem::file_size(argv[1]);
    planeslate::LiveryUpdate update(storage,argv[3],size,argv[4]);
    std::ifstream source(argv[1],std::ios::binary);char block[773];
    while(source){source.read(block,sizeof(block));auto n=source.gcount();if(n&&!update.write(block,n,1000)){std::cerr<<update.error();return 1;}}
    if(!update.finish(1001)){std::cerr<<update.error();return 1;}
    std::cout<<"Installed and verified\n";return 0;
}
