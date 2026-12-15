#include "planeslate/place_search.hpp"
#include "planeslate/place_index.hpp"
#include "planeslate/place_folding.hpp"
#include <ArduinoJson.h>
#include <zlib.h>
#include <zutil.h>
#include <inftrees.h>
#include <inflate.h>
#include <algorithm>
#include <array>
#include <cstdlib>

namespace planeslate {
namespace {
void fold_into(const std::string& input,std::string& output) {
    output.clear();output.reserve(input.size());
    for(std::size_t i=0;i<input.size();) {
        const auto start=i;unsigned char first=input[i++];std::uint32_t code=first;
        if(first<128){output+=static_cast<char>(first>='A'&&first<='Z'?first+32:first);continue;}
        unsigned tail=first<128?0:(first&224)==192?1:(first&240)==224?2:(first&248)==240?3:0;
        for(unsigned n=0;n<tail&&i<input.size();++n)code=(code&((n==0)?(tail==1?31:tail==2?15:7):0xffffffffu))<<6|(static_cast<unsigned char>(input[i++])&63);
        auto found=std::lower_bound(std::begin(place_folding),std::end(place_folding),code,[](const PlaceFold& entry,std::uint32_t value){return entry.code<value;});
        if(found!=std::end(place_folding)&&found->code==code)output+=found->text;
        else output.append(input,start,i-start);
    }
}
std::string fold(const std::string& input){std::string output;fold_into(input,output);return output;}
}
struct PlaceSearch::State {
    std::vector<Asset> assets;std::vector<std::string> words;
    std::vector<std::string> matches,exact_airports;std::size_t asset=0,expanded=0;
    z_stream stream{};bool active=false,done=false,error=false,quoted=false,escaped=false;
    unsigned depth=0;std::string row,folded;
    const PlaceIndex* index=nullptr;bool indexed=false;
    unsigned phase=0,cursor=0,start=0;std::vector<unsigned> ids;std::string query;
    std::array<std::uint8_t,16384> input{};std::size_t loaded=0;
    ~State(){if(active)inflateEnd(&stream);}
    bool matches_key(const std::string& key) const {
        return std::all_of(words.begin(),words.end(),[&](const std::string& word){return key.find(word)!=std::string::npos;});
    }
    bool matches_index(std::string_view key)const{return std::all_of(words.begin(),words.end(),[&](const std::string& word){return key.find(word)!=std::string_view::npos;});}
    bool prefix(std::string_view key)const{return key.size()>=words[0].size()&&key.substr(0,words[0].size())==words[0];}
    void add(unsigned i){for(auto previous:ids)if(index->same_row(previous,i))return;ids.push_back(i);matches.emplace_back(index->row(i));if(matches.size()==20)done=true;}
    bool indexed_step(std::size_t budget){
        if(!indexed){start=index->lower_bound(words[0]);cursor=start;indexed=true;}
        while(budget--&&!done){
            if(phase<2&&(cursor==index->count()||!prefix(index->key(cursor)))){
                if(phase==0&&!matches.empty()){done=true;break;}
                ++phase;cursor=phase==1?start:0;
                continue;
            }
            if(cursor==index->count()){done=true;break;}
            const auto i=cursor++;const auto key=index->key(i);
            if(phase==0){if(words.size()==1&&words[0].size()>=3&&words[0].size()<=4&&index->code(i)&&key==words[0])add(i);}
            else if(!index->code(i)&&matches_index(key))add(i);
        }
        return done;
    }
    void candidate() {
        // Most rows can be rejected before allocating a JSON document.
        // Reuse one bounded buffer across 235,000 city rows instead of making
        // a fresh heap allocation for every candidate in an exhaustive scan.
        fold_into(row,folded);
        if(!matches_key(folded)&&row.find('\\')==std::string::npos)return;
        JsonDocument doc;
        if(deserializeJson(doc,row)||!doc.is<JsonArray>()||doc.size()<5){error=done=true;return;}
        std::string key;
        for(unsigned i:{0u,1u,5u,6u,7u})if(i<doc.size()&&doc[i].is<const char*>()){key+=doc[i].as<const char*>();key+=' ';}
        fold_into(key,folded);
        if(matches_key(folded)){
            matches.push_back(row);
            if(asset==0&&words.size()==1&&words[0].size()>=3&&words[0].size()<=4){
                for(unsigned i:{5u,6u})if(i<doc.size()&&doc[i].is<const char*>()&&fold(doc[i].as<const char*>())==words[0]){exact_airports.push_back(row);break;}
            }
        }
        if(matches.size()==20)done=true;
    }
    void consume(char value) {
        if(depth==2){row+=value;if(row.size()>2048){error=done=true;return;}}
        if(quoted){if(escaped)escaped=false;else if(value=='\\')escaped=true;else if(value=='"')quoted=false;return;}
        if(value=='"'){quoted=true;return;}
        if(value=='['){if(++depth==2)row="[";else if(depth>2)error=done=true;}
        else if(value==']'){if(depth==2)candidate();if(!depth)error=done=true;else --depth;}
    }
};
PlaceSearch::PlaceSearch()=default;
PlaceSearch::~PlaceSearch()=default;
void PlaceSearch::cancel(){state_.reset();}
bool PlaceSearch::begin(const std::string& query,const std::vector<Asset>& assets) {
    cancel();if(query.size()<2||query.size()>80||assets.empty())return false;
    auto state=std::make_unique<State>();std::string word;
    for(unsigned char c:fold(query)){if(c<32||c==127)return false;if(c==' '){if(!word.empty()){state->words.push_back(word);word.clear();}}else word+=c;}
    if(!word.empty())state->words.push_back(word);
    if(state->words.empty()||state->words.size()>8)return false;
    for(const auto& item:state->words){if(!state->query.empty())state->query+=' ';state->query+=item;}
    state->assets=assets;state->index=index_;
    if(index_&&index_->ready()&&cache_index_==index_&&
       (state->query==cache_query_||(cache_complete_&&!cache_query_.empty()&&state->query.compare(0,cache_query_.size(),cache_query_)==0))){
        state->indexed=true;
        state->phase=cache_complete_?2:0;
        // An exhaustive cached result is safe to narrow, never a truncated set.
        for(unsigned pass=0;pass<2;++pass)for(auto i:cache_rows_)if(state->matches_index(index_->key(i))&&state->prefix(index_->key(i))==(pass==0))state->add(i);
        state->done=true;
    }
    state_=std::move(state);return true;
}
void PlaceSearch::remember(){if(state_&&state_->index&&state_->indexed&&state_->done&&!state_->error){cache_index_=state_->index;cache_query_=state_->query;cache_rows_=state_->ids;cache_complete_=state_->phase==2&&state_->matches.size()<20;}}
bool PlaceSearch::step(std::size_t budget) {
    if(!state_||state_->done){remember();return true;}
    auto& s=*state_;std::array<unsigned char,4096> output{};
    if(s.index){
        if(s.index->ready()){const auto done=s.indexed_step(std::max<std::size_t>(1,budget/16));if(done)remember();return done;}
        if(s.index->warming())return false;
        s.index=nullptr; // Allocation/validation failure retains streaming search.
    }
    while(budget&&!s.done) {
        if(!s.active){
            if(s.asset==s.assets.size()){s.done=true;break;}
            s.stream={};
            s.stream.zalloc=[](void*,unsigned count,unsigned size)->void*{return std::calloc(count,size);};
            s.stream.zfree=[](void*,void* pointer){std::free(pointer);};
            // The pinned PNGdec inflater expects caller-allocated state/window.
            auto* decoder=static_cast<inflate_state*>(std::calloc(1,sizeof(inflate_state)));
            if(!decoder){s.error=s.done=true;break;}
            decoder->window=static_cast<unsigned char*>(std::calloc(1,32768));
            if(!decoder->window){std::free(decoder);s.error=s.done=true;break;}
            s.stream.state=reinterpret_cast<internal_state*>(decoder);
            s.loaded=0;
            s.stream.next_in=const_cast<Bytef*>(s.assets[s.asset].first);
            s.stream.avail_in=s.assets[s.asset].first?s.assets[s.asset].second:0;
            if(inflateInit2(&s.stream,31)!=Z_OK){std::free(decoder->window);std::free(decoder);s.error=s.done=true;break;}
            s.active=true;s.depth=0;s.quoted=s.escaped=false;s.expanded=0;
        }
        const auto& asset=s.assets[s.asset];
        if(asset.read&&!s.stream.avail_in&&s.loaded<asset.second){
            const auto wanted=std::min(s.input.size(),asset.second-s.loaded);
            const int count=asset.read(s.input.data(),wanted);
            if(count<=0||static_cast<std::size_t>(count)>wanted){s.error=s.done=true;break;}
            s.loaded+=count;s.stream.next_in=s.input.data();s.stream.avail_in=count;
        }
        s.stream.next_out=output.data();s.stream.avail_out=std::min(budget,output.size());const auto available=s.stream.avail_out;
        const auto status=inflate(&s.stream,Z_NO_FLUSH,1);const auto count=available-s.stream.avail_out;budget-=count;s.expanded+=count;
        if(s.expanded>32*1024*1024){s.error=s.done=true;break;}
        for(unsigned i=0;i<count&&!s.done;++i)s.consume(static_cast<char>(output[i]));
        if(s.done)break;
        if(status==Z_STREAM_END){
            inflateEnd(&s.stream);s.active=false;++s.asset;
            if(s.depth||s.quoted){s.error=s.done=true;}
            else if(!s.exact_airports.empty()){s.matches=s.exact_airports;s.done=true;}
        }
        else if(status!=Z_OK||(!count&&(!asset.read||s.stream.avail_in||s.loaded==asset.second))){s.error=s.done=true;}
    }
    return s.done;
}
bool PlaceSearch::failed() const{return !state_||state_->error;}
std::string PlaceSearch::result() const {
    std::string output="[";if(state_)for(const auto& row:state_->matches){if(output.size()>1)output+=',';output+=row;}return output+"]";
}
std::optional<Position> PlaceSearch::airport_position(const std::string& code) const {
    if(!state_||!state_->done||state_->error||!valid_airport_mode_code(code))return {};
    for(const auto& raw:state_->matches){
        JsonDocument row;
        if(deserializeJson(row,raw)||!row.is<JsonArray>()||(row[5]!=code&&row[6]!=code)||
           !row[2].is<double>()||!row[3].is<double>())continue;
        Position position{row[2].as<double>(),row[3].as<double>()};
        if(valid_position(position))return position;
    }
    return {};
}
}
