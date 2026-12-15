#include "planeslate/place_index.hpp"
#include <picosha2.h>
#include <ArduinoJson.h>
#include <zlib.h>
#include <zutil.h>
#include <inftrees.h>
#include <inflate.h>
#include <array>
#include <algorithm>
#include <cstdlib>
#include <cstring>
namespace planeslate {
namespace {
unsigned u32(const std::uint8_t* p){return unsigned(p[0])|(unsigned(p[1])<<8)|(unsigned(p[2])<<16)|(unsigned(p[3])<<24);}
unsigned u16(const std::uint8_t* p){return unsigned(p[0])|(unsigned(p[1])<<8);}
}
struct PlaceIndex::State {
    std::array<PlaceSearch::Asset,3> assets{};std::array<std::uint8_t*,3> data{};std::array<unsigned,3> sizes{};
    Release release;z_stream stream{};bool active=false,ready=false,error=false;
    unsigned asset=0,written=0,validate=0,records=0,pool_bytes=0;std::size_t total=0;
    picosha2::hash256_one_by_one digest;unsigned digest_asset=1;std::size_t digest_offset=0;
    ~State(){if(active)inflateEnd(&stream);for(auto p:data)if(p)release(p);}
    const std::uint8_t* record(unsigned i)const{return data[0]+96+i*12;}
    const char* pool()const{return reinterpret_cast<const char*>(data[0]+96+records*12);}
    std::string_view key(unsigned i)const{unsigned start=u32(record(i)),end=i+1<records?u32(record(i+1)):pool_bytes;return {pool()+start,end-start-1};}
};
PlaceIndex::PlaceIndex()=default;PlaceIndex::~PlaceIndex()=default;
bool PlaceIndex::prepare(PlaceSearch::Asset index,const std::vector<PlaceSearch::Asset>& sources,Allocate allocate,Release release){
    state_.reset();if(sources.size()!=2||!allocate||!release)return false;
    auto s=std::make_unique<State>();s->release=std::move(release);s->assets={index,sources[0],sources[1]};
    for(unsigned i=0;i<3;++i){const auto a=s->assets[i];if(!a.first||a.second<18||a.second>8*1024*1024)return false;s->sizes[i]=u32(a.first+a.second-4);if(!s->sizes[i]||s->sizes[i]>16*1024*1024)return false;s->total+=s->sizes[i];}
    if(s->total>24*1024*1024)return false;
    // Largest allocation first reduces fragmentation in the Mini's PSRAM.
    for(unsigned i:{2u,0u,1u}){s->data[i]=static_cast<std::uint8_t*>(allocate(s->sizes[i]));if(!s->data[i])return false;}
    state_=std::move(s);return true;
}
bool PlaceIndex::warm_step(std::size_t budget){
    if(!state_||state_->ready||state_->error)return true;auto& s=*state_;
    auto fail=[&]{s.error=true;if(s.active){inflateEnd(&s.stream);s.active=false;}for(auto& p:s.data)if(p){s.release(p);p=nullptr;}return true;};
    while(budget&&s.asset<3){
        if(!s.active){s.stream={};auto* decoder=static_cast<inflate_state*>(std::calloc(1,sizeof(inflate_state)));if(!decoder)return fail();decoder->window=static_cast<unsigned char*>(std::calloc(1,32768));if(!decoder->window){std::free(decoder);return fail();}s.stream.state=reinterpret_cast<internal_state*>(decoder);s.stream.next_in=const_cast<Bytef*>(s.assets[s.asset].first);s.stream.avail_in=s.assets[s.asset].second;if(inflateInit2(&s.stream,31)!=Z_OK){std::free(decoder->window);std::free(decoder);return fail();}s.active=true;s.written=0;}
        if(s.written==s.sizes[s.asset])return fail();
        const auto room=std::min<std::size_t>({budget,65536,s.sizes[s.asset]-s.written});s.stream.next_out=s.data[s.asset]+s.written;s.stream.avail_out=room;
        const auto status=inflate(&s.stream,Z_NO_FLUSH,1);const auto produced=room-s.stream.avail_out;s.written+=produced;budget-=produced;
        if(status==Z_STREAM_END){if(s.written!=s.sizes[s.asset]||s.stream.avail_in)return fail();inflateEnd(&s.stream);s.active=false;++s.asset;}
        else if(status!=Z_OK||!produced)return fail();
    }
    if(s.asset<3)return false;
    if(!s.records){
        if(s.sizes[0]<96||std::memcmp(s.data[0],"PLPLACE1",8))return fail();s.records=u32(s.data[0]+8);s.pool_bytes=u32(s.data[0]+12);
        if(!s.records||s.records>400000||!s.pool_bytes||96ull+s.records*12ull+s.pool_bytes!=s.sizes[0]||u32(s.data[0]+16)!=s.sizes[1]||u32(s.data[0]+20)!=s.sizes[2]||u32(s.data[0]+24)!=12||u32(s.data[0]+28))return fail();
    }
    // PicoSHA2 copies each process() range into its internal vector before
    // consuming it. Feed at most 1 KiB and retain the tick's work budget.
    while(budget&&s.digest_asset<=2){
        const auto a=s.assets[s.digest_asset];const auto amount=std::min<std::size_t>({budget,1024,a.second-s.digest_offset});
        s.digest.process(a.first+s.digest_offset,a.first+s.digest_offset+amount);s.digest_offset+=amount;budget-=amount;
        if(s.digest_offset==a.second){
            s.digest.finish();std::array<unsigned char,32> actual{};s.digest.get_hash_bytes(actual.begin(),actual.end());
            if(std::memcmp(actual.data(),s.data[0]+32*s.digest_asset,32))return fail();
            ++s.digest_asset;s.digest_offset=0;s.digest.init();
        }
    }
    if(s.digest_asset<=2)return false;
    unsigned remaining=std::max<std::size_t>(1,budget/12);
    while(remaining--&&s.validate<s.records){unsigned i=s.validate++;const auto r=s.record(i);const unsigned start=u32(r),end=i+1<s.records?u32(s.record(i+1)):s.pool_bytes,offset=u32(r+4),length=u16(r+8),asset=r[10],kind=r[11];
        if(asset>1||kind>1||(kind&&asset!=0)||!length||length>2048||offset>s.sizes[asset+1]||length>s.sizes[asset+1]-offset||start>=end||end>s.pool_bytes||end-start>4096||s.pool()[end-1]!=0||std::memchr(s.pool()+start,0,end-start-1))return fail();
        if(i&&s.key(i-1)>s.key(i))return fail();
        if(s.data[asset+1][offset]!='['||s.data[asset+1][offset+length-1]!=']')return fail();
    }
    if(s.validate==s.records)s.ready=true;return s.ready;
}
bool PlaceIndex::ready()const{return state_&&state_->ready;}
bool PlaceIndex::failed()const{return !state_||state_->error;}
bool PlaceIndex::warming()const{return state_&&!state_->ready&&!state_->error;}
std::size_t PlaceIndex::bytes()const{return state_&&!state_->error?state_->total:0;}
unsigned PlaceIndex::count()const{return ready()?state_->records:0;}
std::string_view PlaceIndex::key(unsigned i)const{return ready()&&i<count()?state_->key(i):std::string_view{};}
std::string_view PlaceIndex::row(unsigned i)const{if(!ready()||i>=count())return {};const auto r=state_->record(i);return {reinterpret_cast<const char*>(state_->data[r[10]+1]+u32(r+4)),u16(r+8)};}
bool PlaceIndex::code(unsigned i)const{return ready()&&i<count()&&state_->record(i)[11];}
bool PlaceIndex::same_row(unsigned a,unsigned b)const{return ready()&&a<count()&&b<count()&&state_->record(a)[10]==state_->record(b)[10]&&u32(state_->record(a)+4)==u32(state_->record(b)+4);}
unsigned PlaceIndex::lower_bound(const std::string& word)const{unsigned lo=0,hi=count();while(lo<hi){unsigned mid=lo+(hi-lo)/2;if(key(mid)<word)lo=mid+1;else hi=mid;}return lo;}
std::optional<Position> PlaceIndex::airport_position(const std::string& code_text)const{
    if(!ready()||code_text.size()<3||code_text.size()>4||code_text.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ")!=std::string::npos)return {};
    auto folded=code_text;for(char& ch:folded)ch+=32;
    for(unsigned i=lower_bound(folded);i<count()&&key(i)==folded;++i){if(!code(i))continue;const auto raw=row(i);JsonDocument doc;if(deserializeJson(doc,raw.data(),raw.size())||!doc.is<JsonArray>()||doc.size()<8)continue;
        if(doc[5]!=code_text&&doc[6]!=code_text)continue;if(!doc[2].is<double>()||!doc[3].is<double>())continue;Position position{doc[2].as<double>(),doc[3].as<double>()};if(valid_position(position))return position;
    }return {};
}

}
