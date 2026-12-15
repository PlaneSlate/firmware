#include "planeslate/aircraft_details.hpp"
#include "planeslate/json_helpers.hpp"
#include <ArduinoJson.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
namespace planeslate {
namespace {
std::string source_text(JsonVariantConst value,bool german,unsigned depth=0){
    if(depth>3)return {};
    if(value.is<const char*>()){
        auto text=value.as<std::string>();if(text.size()>1600)return {};
        text.erase(std::remove_if(text.begin(),text.end(),[](unsigned char c){return c<32&&c!='\n'&&c!='\t';}),text.end());return text;
    }
    std::string result;
    auto append=[&](const std::string& text){if(!text.empty()&&result.size()+text.size()<6000){if(!result.empty())result+='\n';result+=text;}};
    if(value.is<JsonArrayConst>()){
        unsigned count=0;for(const auto item:value.as<JsonArrayConst>()){if(++count>12)break;append(source_text(item,german,depth+1));}return result;
    }
    if(!value.is<JsonObjectConst>())return {};
    const auto preferred=value[german?"de":"en"],other=value[german?"en":"de"];
    if(!preferred.isNull()||!other.isNull())return source_text(preferred.isNull()?other:preferred,german,depth+1);
    struct Field {const char* key;const char* de;const char* en;};
    static constexpr Field fields[]={
        {"id","Datenquelle","Data source"},{"version","Datenstand","Version"},{"definition","Definition","Definition"},
        {"title","Quelle","Source"},{"name","Quelle","Source"},{"publisher","Herausgeber","Publisher"},
        {"attribution","Quellenangabe","Attribution"},{"url","Artikel","Article"},
        {"license","Lizenz","Licence"},{"license_url","Lizenzbedingungen","Licence terms"},
        {"contributors","Mitwirkende / Versionsgeschichte","Contributors / history"},
        {"revision_url","Verwendete Artikelversion","Article revision"},{"retrieved_at","Abgerufen","Retrieved"},
        {"modification","Bearbeitung","Modification"},{"adaptation","Anpassung","Adaptation"},
        {"section","Abschnitt","Section"}
    };
    for(const auto& field:fields){auto text=source_text(value[field.key],german,depth+1);if(!text.empty())append(std::string(german?field.de:field.en)+": "+text);}
    static constexpr Field technical[]={
        {"length_m","Länge","Length"},{"wingspan_m","Spannweite","Wingspan"},{"height_m","Höhe","Height"},
        {"range_km","Reichweite","Range"},{"range_kind","Reichweitendefinition","Range definition"},
        {"mtow_kg","Maximales Startgewicht","Maximum take-off weight"},
        {"typical_seats","Sitzplätze","Seating"},{"typical_seating_min","Sitzplätze (Minimum)","Seating (minimum)"},
        {"typical_seating_max","Sitzplätze (Maximum)","Seating (maximum)"},
        {"variant_notes","Variantenhinweise","Variant notes"},{"description_de","Deutscher Text","German text"},
        {"description_en","Englischer Text","English text"},{"wikipedia_url","Wikipedia","Wikipedia"}
    };
    for(const auto& field:technical){const auto text=source_text(value[field.key],german,depth+1);if(!text.empty())append(std::string(german?field.de:field.en)+"\n"+text);}
    return result;
}
std::string source_blocks(JsonVariantConst a,JsonVariantConst b,bool german){
    auto first=source_text(a,german),second=source_text(b,german);
    if(second.empty()||second==first)return first;
    return first.empty()?second:first+"\n\n"+second;
}
}

bool valid_article_url(const std::string& url){
    if(url.size()>2048||url.find_first_of("\r\n\t <>\\\"")!=std::string::npos)return false;
    for(const auto* prefix:{"https://de.wikipedia.org/wiki/","https://en.wikipedia.org/wiki/"}){
        const std::string p=prefix;if(url.compare(0,p.size(),p)==0&&url.size()>p.size()&&url.find('?')==std::string::npos)return true;
    }return false;
}
std::string detail_article(const std::string& de,const std::string& en,bool german,bool& fallback){
    fallback=false;const auto& preferred=german?de:en;const auto& other=german?en:de;
    if(valid_article_url(preferred))return preferred;if(valid_article_url(other)){fallback=true;return other;}return {};
}
DetailCatalog load_detail_catalog(CatalogLibrary& library,const Aircraft& a){
    DetailCatalog out;out.key=a.type_icao+":"+(a.catalog?a.catalog->airline_id:"");out.status="missing";
    detail::BudgetAllocator allocator(32768,true);JsonDocument row(&allocator);
    auto text=[](JsonVariantConst v,unsigned limit=1200){auto s=v.is<const char*>()?v.as<std::string>():std::string{};return s.size()<=limit?s:std::string{};};
    auto read=[&](const Blob& blob){row.clear();if(blob.status==ReadStatus::error)out.status="error";return blob.status==ReadStatus::ok&&!deserializeJson(row,blob.data);};
    auto number=[](JsonVariantConst v)->std::optional<double>{if(!v.is<double>())return {};const double x=v.as<double>();return std::isfinite(x)&&x>0?std::optional<double>{x}:std::nullopt;};
    if(read(library.lookup("aircraft",a.type_icao))){
        const auto data=row["type_data"].is<JsonObject>()?row["type_data"].as<JsonVariant>():row.as<JsonVariant>();
        out.status="ok";out.manufacturer=text(row["manufacturer"]);out.model=text(row["model"]);
        out.description_de=text(data["description_de"],2400);out.description_en=text(data["description_en"],2400);
        out.wikipedia_de=text(data["wikipedia_url_de"]);out.wikipedia_en=text(data["wikipedia_url_en"]);
        if(out.wikipedia_de.empty())out.wikipedia_de=text(data["wikipedia"]["de"]["url"],2048);
        if(out.wikipedia_en.empty())out.wikipedia_en=text(data["wikipedia"]["en"]["url"],2048);
        const auto generic=text(data["wikipedia_url"],2048);if(generic.find("https://de.wikipedia.org/wiki/")==0&&out.wikipedia_de.empty())out.wikipedia_de=generic;if(generic.find("https://en.wikipedia.org/wiki/")==0&&out.wikipedia_en.empty())out.wikipedia_en=generic;
        out.length_m=number(data["length_m"]);out.span_m=number(data["wingspan_m"]);out.height_m=number(data["height_m"]);
        out.range_km=number(data["range_km"]);out.mtow_kg=number(data["mtow_kg"]);
        out.typical_seats=text(data["typical_seats"],120);
        out.engine_type=text(row["engine_type"],60);out.engine_count=text(row["engine_count"],20);out.wake_category=text(row["wake_turbulence_category"],60);
        if(auto n=number(data["typical_seating_min"]);n&&*n<=1500&&std::floor(*n)==*n)out.seats_min=unsigned(*n);
        if(auto n=number(data["typical_seating_max"]);n&&*n<=1500&&std::floor(*n)==*n)out.seats_max=unsigned(*n);
        if(out.seats_min&&out.seats_max&&*out.seats_min>*out.seats_max){out.seats_min.reset();out.seats_max.reset();}
        out.variant=text(data["variant_notes"]);out.range_definition=text(data["range_kind"]);
        out.sources=source_blocks(data["sources"],data["wikipedia"],false);
        out.sources_de=source_blocks(data["sources"],data["wikipedia"],true);
        if(!out.length_m&&!out.span_m&&!out.height_m&&!out.range_km&&!out.mtow_kg&&!out.seats_min&&!out.seats_max&&out.typical_seats.empty()&&out.description_de.empty()&&out.description_en.empty()&&out.wikipedia_de.empty()&&out.wikipedia_en.empty())out.status="basic";
    }
    // Only an already resolved stable operator identity authorizes this lookup.
    if(a.catalog&&!a.catalog->airline_unverified&&!a.catalog->airline_id.empty()&&read(library.lookup("airlines",a.catalog->airline_id))){
        out.airline_id=a.catalog->airline_id;out.airline_name=text(row["airline_name"]);out.full_name=text(row["full_name"]);
        out.country=text(row["registered_in"]);out.country_code=text(row["country_code"]);out.iata=text(row["iata"]);out.icao=text(row["icao"]);out.callsign=text(row["callsign"]);
        out.airline_description_de=text(row["description_de"],2400);out.airline_description_en=text(row["description_en"],2400);
        out.airline_wikipedia_de=text(row["wikipedia_url_de"]);out.airline_wikipedia_en=text(row["wikipedia_url_en"]);out.airline_sources=source_text(row["sources"],false);out.airline_sources_de=source_text(row["sources"],true);
    }return out;
}
std::string squawk_text(std::optional<std::uint16_t> value){
    if(!value||*value>7777)return "—";char out[5];std::snprintf(out,sizeof(out),"%04u",unsigned(*value));
    for(char c:std::string(out))if(c<'0'||c>'7')return "—";return out;
}
const std::vector<SquawkRule>& squawk_rules(){
    static const std::vector<SquawkRule> rules{
        {7500,7500,"International","Widerrechtlicher Eingriff","Unlawful interference","Vorgesehener Code für widerrechtlichen Eingriff. Der Empfang allein bestätigt kein Ereignis.","Designated code for unlawful interference. Reception alone does not confirm an event.","special","current","https://www.faa.gov/air_traffic/publications/atpubs/aim_html/chap4_section_1.html","2026-11-03"},
        {7600,7600,"International","Funkverbindung ausgefallen","Radio communication failure","Vorgesehener Code für den Ausfall der Funkverbindung; keine Aussage über Ursache oder Verlauf.","Designated code for radio communication failure; cause and circumstances are unknown.","special","current","https://regulatorylibrary.caa.co.uk/923-2012/Content/Regs/03000_SERA13005_SSR_transponder_Mode_A_code_setting.htm","2026-11-03"},
        {7700,7700,"International","Notlage","Emergency","Allgemeiner Notfallcode. Art und Ursache lassen sich aus dem Code nicht bestimmen.","General emergency code. The nature and cause cannot be inferred from the code.","special","current","https://www.faa.gov/air_traffic/publications/atpubs/aim_html/chap4_section_1.html","2026-11-03"},
        {1200,1200,"USA","Sichtflug (bedingt)","VFR (conditional)","Für Sichtflug, sofern ATC keinen anderen Code anweist. Nur regionale Referenz.","VFR unless ATC instructs otherwise. Regional reference only.","regional","current","https://www.faa.gov/air_traffic/publications/atpubs/aim_html/chap4_section_1.html","2026-11-03"},
        {1202,1202,"USA","Segelflug (VFR)","Glider (VFR)","VFR-Segelflug nach FAA AIM; betrieblicher Kontext erforderlich.","VFR gliders under FAA AIM; operational context is required.","regional","current","https://www.faa.gov/air_traffic/publications/atpubs/aim_html/chap4_section_1.html","2026-11-03"},
        {2000,2000,"UK / SERA","Ohne Codeanweisung (bedingt)","No code instruction (conditional)","Ohne ATS-Codeanweisung, soweit kein anderer behördlich vorgeschriebener Code gilt.","In the absence of ATS code instructions, unless another authority-prescribed code applies.","regional","current","https://regulatorylibrary.caa.co.uk/923-2012/Content/Regs/03000_SERA13005_SSR_transponder_Mode_A_code_setting.htm","2026-11-03"},
        {7000,7000,"UK / SERA","Ohne ATS-Dienst (bedingt)","No ATS service (conditional)","Ohne Flugverkehrsdienst, sofern die zuständige Behörde nichts anderes vorschreibt. Keine automatische Interpretation.","When not receiving ATS, unless the competent authority prescribes otherwise. Not applied automatically.","regional","current","https://regulatorylibrary.caa.co.uk/923-2012/Content/Regs/03000_SERA13005_SSR_transponder_Mode_A_code_setting.htm","2026-11-03"}
    };return rules;
}
const SquawkRule* international_squawk(std::optional<std::uint16_t> code){if(squawk_text(code)=="—")return nullptr;for(const auto& r:squawk_rules())if(std::string(r.scope)=="International"&&*code>=r.first&&*code<=r.last)return &r;return nullptr;}
std::string squawk_meaning(std::optional<std::uint16_t> code,bool german){
    if(squawk_text(code)=="—")return german?"Kein Squawk empfangen":"No squawk received";
    if(const auto* rule=international_squawk(code))return german?rule->title_de:rule->title_en;
    return german?"Transpondercode zur Identifikation":"ATC identification code";
}
std::string squawk_explanation(std::optional<std::uint16_t> code,bool german){
    const auto text=squawk_text(code);if(text=="—")return german?"Es liegt kein gültiger Squawk vor.":"No valid squawk is available.";
    if(const auto* rule=international_squawk(code))return german?rule->description_de:rule->description_en;
    return german?"Code "+text+" dient der Zuordnung durch die Flugsicherung. Eine besondere Bedeutung ist dafür nicht verifiziert; die konkrete Verwendung hängt von Region und Zuweisung ab.":"Code "+text+" supports identification by air traffic control. No special meaning has been verified; its specific use depends on region and assignment.";
}
const AircraftTrail* detail_trail(const TrailStorage* storage,const std::string& id){
    const auto key=aircraft_trail_key(id);if(!storage||!key)return nullptr;for(const auto& t:storage->aircraft)if(t.key==key)return &t;return nullptr;
}
ProximityEstimate proximity_estimate(const AircraftTrail* trail,Position home,Millis now){
    ProximityEstimate result;if(!trail||!valid_position(home))return result;double first=0,last=0;Millis begin=0,end=0;unsigned samples=0;
    for(unsigned i=0;i<trail->count;++i){const auto& p=trail->point(i);if(now<p.at||now-p.at>=trail_lifetime)continue;const double distance=distance_km(home,p.position());
        if(!result.minimum_km||distance<*result.minimum_km)result.minimum_km=distance;
        if(now-p.at<=60000){
            if(!samples||p.starts_segment()){first=distance;begin=p.at;samples=0;}
            last=distance;end=p.at;++samples;
        }
    }
    const bool moving=std::abs(last-first)>.3;
    result.trend_known=samples>=2&&end>=begin+20000&&now-end<30000&&(moving||samples>=3);
    if(result.trend_known&&moving)result.trend=last<first?-1:1;
    return result;
}
bool AirlineDayStore::observe(const std::string& day,const std::vector<PositionedAircraft>& population){
#if defined(ARDUINO_ARCH_ESP32)
    // Skip this optional summary before a PSRAM allocation can fail. The
    // collector and immutable trail publishers have their own fixed pools.
    if(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)<512*1024){ready_=false;return false;}
#endif
    if(day.size()!=10)return false;
    if(day!=day_||!ready_){
        rows_.clear();day_=day;ready_=false;partial_=true;const auto blob=store_.load("airline-day",256*1024);
        if(blob.status==ReadStatus::error)return false;
        if(blob.status==ReadStatus::ok){detail::BudgetAllocator budget(384*1024,true);JsonDocument doc(&budget);if(deserializeJson(doc,blob.data)||doc["schema"]!=1)return false;
            if(doc["day"]==day){if(!doc["rows"].is<JsonArray>()||doc["rows"].size()>2048)return false;
                for(const auto r:doc["rows"].as<JsonArrayConst>()){if(r.size()!=3||!valid_icao24(r[0].as<std::string>()))return false;rows_.push_back({r[0].as<std::string>(),r[1].as<std::string>(),r[2].as<std::string>()});}}
        }ready_=true;
    }if(!ready_)return false;bool changed=false;
    for(const auto& p:population){const auto& a=p.aircraft;if(a.vehicle||!valid_icao24(a.icao24)||!a.catalog||a.catalog->airline_unverified||a.catalog->airline_id.empty())continue;
        auto id=a.icao24;for(char& c:id)if(c>='A'&&c<='F')c+=32;
        auto found=std::find_if(rows_.begin(),rows_.end(),[&](const auto& row){return row.id==id&&row.airline==a.catalog->airline_id;});
        if(found==rows_.end()){if(rows_.size()>=2048)continue;rows_.push_back({id,a.catalog->airline_id,a.type_icao});changed=true;}
        else if(found->type!=a.type_icao&&!a.type_icao.empty()){found->type=a.type_icao;changed=true;}
    }
    if(changed){detail::BudgetAllocator budget(384*1024,true);JsonDocument doc(&budget);doc["schema"]=1;doc["day"]=day_;auto array=doc["rows"].to<JsonArray>();for(const auto& row:rows_){auto r=array.add<JsonArray>();r.add(row.id);r.add(row.airline);r.add(row.type);}std::string raw;serializeJson(doc,raw);if(!store_.save("airline-day",raw,256*1024)){ready_=false;return false;}}
    return true;
}
AirlineDaySummary AirlineDayStore::summary(const std::string& id)const{
    AirlineDaySummary result;result.available=ready_&&!id.empty();result.day=day_;result.partial=partial_;std::map<std::string,std::set<std::string>> types;std::set<std::string> aircraft;
    for(const auto& r:rows_)if(r.airline==id){aircraft.insert(r.id);if(!r.type.empty())types[r.type].insert(r.id);}
    result.encounters=result.aircraft=unsigned(aircraft.size());for(const auto& t:types)result.types.push_back({t.first,{},{},t.second.size()});
    std::sort(result.types.begin(),result.types.end(),[](const auto& a,const auto& b){return a.count!=b.count?a.count>b.count:a.code<b.code;});if(result.types.size()>3)result.types.resize(3);return result;
}
}
