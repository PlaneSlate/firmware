#include "planeslate/missing_reports.hpp"
#include "planeslate/json_helpers.hpp"
#include <cassert>
#include <map>
#include <iostream>

static int allocations_before_failure=-1;
static unsigned external_calls=0;
void* heap_caps_malloc(std::size_t size,unsigned caps){
    assert(caps==(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));++external_calls;
    if(allocations_before_failure==0)return nullptr;
    if(allocations_before_failure>0)--allocations_before_failure;
    return std::malloc(size);
}
void* heap_caps_realloc(void* pointer,std::size_t size,unsigned caps){
    assert(caps==(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));++external_calls;
    if(allocations_before_failure==0)return nullptr;
    if(allocations_before_failure>0)--allocations_before_failure;
    return std::realloc(pointer,size);
}
struct TestFiles final:planeslate::Files{
    std::map<std::string,std::string> records;unsigned writes=0;
    planeslate::Blob read(const std::string& path,std::size_t limit)override{
        const auto it=records.find(path);if(it==records.end())return {};
        return it->second.size()<=limit?planeslate::Blob{planeslate::ReadStatus::ok,it->second}:planeslate::Blob{planeslate::ReadStatus::error,{}};
    }
    std::unique_ptr<planeslate::Reader> open(const std::string&)override{return {};}
    bool write_sync(const std::string& path,const std::string& body)override{++writes;records[path]=body;return true;}
    bool remove(const std::string& path)override{records.erase(path);return true;}
    bool list(std::vector<std::string>& out)override{out.clear();for(const auto& row:records)out.push_back(row.first);return true;}
};
int main(){
    using namespace planeslate;
    constexpr std::int64_t now=1800000000;
    for(const char* product:{"micro_360","mini_800"})for(unsigned kind=0;kind<3;++kind){
        TestFiles files;Aircraft aircraft;aircraft.registration="HB-TEST";aircraft.airline_icao_hint="ZZZ";aircraft.type_icao="ZZZZ";
        LiveryResult livery;livery.exact_missing=true;
        bool consent=true;unsigned sends=0;
        auto send=[&](const std::string& body){JsonDocument payload;assert(!deserializeJson(payload,body));assert(payload["schema_version"]==1);++sends;return true;};
        auto submit=[&](MissingReports& reports){
            auto current=[&]{return consent;};
            if(kind==0)return reports.submit("A320","ZZZ",livery,product,consent,now,send,current,aircraft.registration);
            if(kind==1)return reports.submit_airline(aircraft,product,consent,now,send,current);
            return reports.submit_aircraft(aircraft,false,product,consent,now,send,current);
        };
        const auto before=external_calls;
        consent=false;MissingReports disabled(files);assert(!submit(disabled));assert(external_calls==before&&files.writes==0&&sends==0);consent=true;
        allocations_before_failure=0;MissingReports empty_failure(files);
        assert(!submit(empty_failure));assert(external_calls>before&&files.writes==0&&sends==0);
        allocations_before_failure=-1;MissingReports successful(files);assert(submit(successful)&&sends==1);
        const auto saved=files.records;const auto writes=files.writes;
        allocations_before_failure=0;MissingReports saved_failure(files);
        assert(!submit(saved_failure)&&files.records==saved&&files.writes==writes&&sends==1);
        allocations_before_failure=-1;MissingReports duplicate(files);
        assert(!submit(duplicate)&&files.records==saved&&files.writes==writes&&sends==1);
        const char* key=kind==0?"missing-reports":kind==1?"missing-airlines":"missing-aircraft";
        JsonDocument ledger;auto encoded=AtomicStore(files).load(key,16384).data;
        assert(!deserializeJson(ledger,encoded));
        for(unsigned i=0;i<128;++i)ledger[kind==0?"A320|ZZZ|N"+std::to_string(i):sha256("fixture-"+std::to_string(i)).substr(0,24)]=now+86400;
        encoded.clear();serializeJson(ledger,encoded);assert(AtomicStore(files).save(key,encoded,16384));
        const auto full=files.records;const auto full_writes=files.writes;
        for(int fail_after:{0,1,2,3}){
            allocations_before_failure=fail_after;MissingReports partial_failure(files);
            assert(!submit(partial_failure)&&files.records==full&&files.writes==full_writes&&sends==1);
        }
        allocations_before_failure=-1;
    }
    std::cout<<"Report ledgers: external-only allocation, consent, allocation failure, durable deduplication; Micro and Mini passed\n";
}
