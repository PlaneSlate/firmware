#include "planeslate/images.hpp"
#include "planeslate/transfer_profile.hpp"
#include <picosha2.h>
namespace planeslate {
namespace {
class CountedFiles final:public Files{
    Files& base;
public:
    std::size_t bytes=0;
    explicit CountedFiles(Files& files):base(files){}
    struct Input:Reader{std::unique_ptr<Reader> inner;std::size_t& bytes;
        Input(std::unique_ptr<Reader> r,std::size_t& n):inner(std::move(r)),bytes(n){}
        int read(char* p,std::size_t n)override{auto result=inner->read(p,n);if(result>0)bytes+=result;return result;}
        bool seek(std::size_t p)override{return inner->seek(p);}};
    Blob read(const std::string& p,std::size_t n)override{auto b=base.read(p,n);bytes+=b.data.size();return b;}
    std::unique_ptr<Reader> open(const std::string& p)override{auto r=base.open(p);return r?std::make_unique<Input>(std::move(r),bytes):nullptr;}
    bool write_sync(const std::string&,const std::string&)override{return false;}
    bool remove(const std::string&)override{return false;}
    bool list(std::vector<std::string>& n)override{return base.list(n);}
};
}
LiveryComparison compare_livery(Files& files,const Aircraft& aircraft,Layout layout,const std::function<bool()>& current){
    LiveryComparison result;CountedFiles counted(files);
    auto measure=[&](LiveryLibrary& library){
        LiveryMeasurement sample;auto before=counted.bytes;auto at=transfer_clock();
        auto asset=library.aircraft(aircraft,layout);sample.lookup_us=transfer_clock()-at;sample.lookup_bytes=counted.bytes-before;
        before=counted.bytes;at=transfer_clock();
        auto image=decode_livery(counted,library,aircraft,layout,asset,layout==Layout::compact?300:640,
            layout==Layout::compact?(aircraft.catalog&&!aircraft.catalog->special_name.empty()?70:88):180,current);
        sample.decode_us=transfer_clock()-at;sample.decode_bytes=counted.bytes-before;sample.cache_bytes=library.cached_index_bytes();
        if(image){picosha2::hash256_one_by_one hash;auto* p=reinterpret_cast<const unsigned char*>(image->pixels.get());
            hash.process(p,p+image->width*image->height*4);hash.finish();sample.pixels=std::to_string(image->width)+":"+std::to_string(image->height)+":"+picosha2::get_hash_hex_string(hash);}
        return sample;
    };
    LiveryLibrary baseline(counted,false),indexed(counted,true);
    if(current&&!current())return result;
    result.baseline=measure(baseline);
    if(current&&!current())return result;
    const auto at=transfer_clock();indexed.aircraft(aircraft,layout);result.warmup_us=transfer_clock()-at;
    if(current&&!current())return result;
    result.indexed=measure(indexed);
    result.identical=!result.baseline.pixels.empty()&&result.baseline.pixels==result.indexed.pixels;
    return result;
}
}
