#pragma once
class CountedCatalogFiles final:public Files {
    DirectoryFiles files_;
    CatalogVerificationCache& cache_;
public:
    std::map<std::string,unsigned> reads;
    unsigned max_chunk=~0u;
    CountedCatalogFiles(const std::string& root,CatalogVerificationCache& cache):files_(root),cache_(cache){}
    CatalogVerificationCache* catalog_verification_cache()override{return &cache_;}
    Blob read(const std::string& p,std::size_t n)override{return files_.read(p,n);}
    struct Input final:Reader {
        std::unique_ptr<Reader> inner;unsigned& calls;unsigned& chunk;
        Input(std::unique_ptr<Reader> r,unsigned& c,unsigned& limit):inner(std::move(r)),calls(c),chunk(limit){}
        int read(char* p,std::size_t n)override{++calls;return inner->read(p,std::min(n,std::size_t(chunk)));}
        bool seek(std::size_t n)override{return inner->seek(n);}
    };
    std::unique_ptr<Reader> open(const std::string& p)override{auto r=files_.open(p);return r?std::make_unique<Input>(std::move(r),reads[p],max_chunk):nullptr;}
    bool write_sync(const std::string& p,const std::string& d)override{return files_.write_sync(p,d);}
    bool remove(const std::string& p)override{return files_.remove(p);}
    bool list(std::vector<std::string>& n)override{return files_.list(n);}
};
void catalog_verification_cases(const std::string& base){
    const auto root=base+"/fixture-airports";CatalogVerificationCache cache;CountedCatalogFiles files(root,cache);
    const auto manifest=files.read("catalog/manifest.json",4096);CHECK(manifest.status==ReadStatus::ok);
    JsonDocument doc;CHECK(!deserializeJson(doc,manifest.data));
    CHECK(verify_catalog_generation(files,manifest.data));CHECK(cache.full_checks()==1);
    // Index validation fetches batches of 16 rows, in addition to the hash stream.
    for(const char* name:{"aircraft","airlines","aliases","registrations"}){
        const auto table=doc["tables"][name];const auto bytes=table["index"]["bytes"].as<unsigned>(),rows=table["entries"].as<unsigned>();
        CHECK(files.reads[table["index"]["path"].as<std::string>()]==(bytes+4095)/4096+1+(rows+15)/16);
    }
    auto reads=files.reads;std::string error="old error";
    CHECK(verify_catalog_generation(files,manifest.data,&error)&&error.empty());CHECK(files.reads==reads&&cache.hits()==1);
    CatalogLibrary first(files),second(files);AirportCatalog airports(files);
    CHECK(first.lookup("airlines","SWR").status==ReadStatus::ok);
    CHECK(second.lookup("aircraft","A320").status==ReadStatus::ok);
    CHECK(airports.nearby({47,8},10,[]{return true;}));CHECK(cache.full_checks()==1&&cache.hits()>=4);
    auto write=[&](const std::string& name,const std::string& data){std::ofstream out(root+"/"+name,std::ios::binary);out<<data;CHECK(out.good());};
    const auto path=doc["tables"]["airlines"]["data"]["path"].as<std::string>();const auto original=files.read(path,1024*1024);CHECK(original.status==ReadStatus::ok);
    write(path,std::string(original.data.size(),'x'));
    CHECK(first.lookup("airlines","SWR").status==ReadStatus::error); // Row hashes remain mandatory after a shared verification.
    CHECK(cache.full_checks()==1);CHECK(!validate_catalog_manifest(files,manifest.data,true)); // Explicit install checks never reuse this cache.
    write(path,original.data);cache.invalidate();
    CHECK(first.lookup("airlines","SWR").status==ReadStatus::ok);CHECK(cache.full_checks()==2); // Existing consumers notice a remount/USB invalidation.
    const auto airport_path=doc["airports"]["path"].as<std::string>();const auto airport_data=files.read(airport_path,1024*1024);CHECK(airport_data.status==ReadStatus::ok);
    write(airport_path,std::string(airport_data.data.size(),'x'));cache.invalidate();
    CHECK(!airports.nearby({47,8},10,[]{return true;}));CHECK(cache.full_checks()==3); // No stale cached airport result after invalidation.
    CHECK(!verify_catalog_generation(files,manifest.data));CHECK(cache.full_checks()==4); // Failures are not remembered.
    write(airport_path,airport_data.data);
    CHECK(verify_catalog_generation(files,manifest.data));CHECK(cache.full_checks()==5);
    CountedCatalogFiles another(root,cache);CHECK(verify_catalog_generation(another,manifest.data));CHECK(cache.full_checks()==6); // A cache cannot authenticate another Files instance.
    doc["revision"]=doc["revision"].as<unsigned>()+1;std::string changed;serializeJson(doc,changed);
    CHECK(verify_catalog_generation(files,changed));CHECK(cache.full_checks()==7); // Any manifest change requires full verification.
    cache.invalidate();files.max_chunk=17;CHECK(verify_catalog_generation(files,manifest.data));CHECK(cache.full_checks()==8); // Short reads across batch boundaries.
    cache.invalidate();CHECK(!verify_catalog_generation(files,"{",&error)&&!error.empty());CHECK(!cache.verified(files,"{"));
}
