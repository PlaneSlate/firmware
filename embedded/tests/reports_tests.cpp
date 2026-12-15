#include "planeslate/missing_reports.hpp"
#include "planeslate/json_helpers.hpp"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <iostream>
#include <map>
using namespace planeslate;
struct Memory:Files{
 std::map<std::string,std::string> values;bool broken=false;
 Blob read(const std::string& p,std::size_t limit)override{if(broken)return {ReadStatus::error,{}};auto i=values.find(p);if(i==values.end())return {};return i->second.size()<=limit?Blob{ReadStatus::ok,i->second}:Blob{ReadStatus::error,{}};}
 std::unique_ptr<Reader> open(const std::string&)override{return {};}
 bool write_sync(const std::string& p,const std::string& b)override{if(broken)return false;values[p]=b;return true;}
 bool remove(const std::string& p)override{values.erase(p);return true;}
 bool list(std::vector<std::string>& names)override{for(const auto& p:values)names.push_back(p.first);return true;}
};
int main(){
 Memory files;MissingReports report(files);LiveryResult missing;missing.exact_missing=true;missing.status=LiveryStatus::missing;
 std::int64_t now=1800000000;unsigned calls=0;std::string sent;bool enabled=true;
 auto current=[&]{return enabled;};auto send=[&](const std::string& body){++calls;sent=body;return true;};
 assert(!report.submit("A320","BAW",missing,"micro_360",false,now,send,current));assert(files.values.empty());
 assert(!report.submit("A320","BAD1",missing,"micro_360",true,now,send,current));
 assert(report.submit("A320","BAW",missing,"micro_360",true,now,send,current));assert(calls==1);
 JsonDocument body;assert(!deserializeJson(body,sent));assert(body["product"]=="micro_360");assert(body.size()==3);
 assert(body["reports"][0]["key"]=="A320|BAW");assert(body["reports"][0]["count"]==1);
 assert(!MissingReports(files).submit("A320","BAW",missing,"mini_800",true,now+3601,send,current));
 assert(MissingReports(files).submit("A320","BAW",missing,"mini_800",true,now+7*86400,send,current));
 Memory failed;auto fail=[&](const std::string&){++calls;return false;};
 assert(!MissingReports(failed).submit("A320","BAW",missing,"mini_800",true,now,fail,current));
 auto previous=calls;assert(!MissingReports(failed).submit("A320","BAW",missing,"mini_800",true,now+3599,fail,current));assert(calls==previous);
 assert(MissingReports(failed).submit("A320","BAW",missing,"mini_800",true,now+3600,send,current));
 Memory broken;broken.broken=true;assert(!MissingReports(broken).submit("A320","BAW",missing,"mini_800",true,now,send,current));
 Memory canceled;enabled=false;assert(!MissingReports(canceled).submit("A320","BAW",missing,"mini_800",true,now,send,current));assert(canceled.values.empty());enabled=true;
 Memory registrations;MissingReports evidence(registrations);
 assert(evidence.submit("A320","BAW",missing,"mini_800",true,now,send,current," g-euaa "));
 assert(!deserializeJson(body,sent));assert(body["reports"][0]["registrations"][0]=="G-EUAA");
 assert(!MissingReports(registrations).submit("A320","BAW",missing,"mini_800",true,now+3601,send,current,"G-EUAA"));
 assert(MissingReports(registrations).submit("A320","BAW",missing,"mini_800",true,now+3601,send,current,"G-EUAB"));
 assert(!deserializeJson(body,sent));assert(body["reports"][0]["registrations"][0]=="G-EUAB");
 assert(!MissingReports(registrations).submit("A320","BAW",missing,"mini_800",true,now+3602,send,current,"G-EUAB"));
 Memory invalid_registration;
 for(const char* product:{"micro_360","mini_800"}){
  Memory military;
  assert(MissingReports(military).submit("A320","BAW",missing,product,true,now,send,current,"15+01"));
  assert(!deserializeJson(body,sent));assert(body["reports"][0]["registrations"][0]=="15+01");
  assert(!MissingReports(military).submit("A320","BAW",missing,product,true,now+3601,send,current,"15+01"));
  assert(MissingReports(military).submit("A320","BAW",missing,product,true,now+3601,send,current,"1501"));
 }
 assert(MissingReports(invalid_registration).submit("A320","BAW",missing,"mini_800",true,now,send,current,"invalid/value"));
 assert(!deserializeJson(body,sent));assert(body["reports"][0]["registrations"].isUnbound());
 missing.exact_missing=false;assert(!MissingReports(canceled).submit("A320","BAW",missing,"mini_800",true,now,send,current));
 Memory airline_files;MissingReports airlines(airline_files);Aircraft unknown;
 unknown.icao24="4b1234";unknown.callsign="SCHOOL12";unknown.type_icao="PC12";unknown.position=Position{47,8};
 unknown.registration=" hb-abc ";unknown.airline_icao_hint="ZZZ";unknown.airline_iata="Z9";unknown.registration_country="Switzerland";
 assert(!airlines.submit_airline(unknown,"mini_800",false,now,send,current));assert(airline_files.values.empty());
 assert(airlines.submit_airline(unknown,"mini_800",true,now,send,current));
 assert(!deserializeJson(body,sent));auto entry=body["reports"][0];
 assert(entry["category"]=="missing_airlines"&&entry["key"]=="ZZZ|HB-ABC");
 assert(entry["registration"]=="HB-ABC"&&entry["icao"]=="ZZZ"&&entry["iata"]=="Z9"&&entry["country"]=="Switzerland");
 assert(entry["icao24"]=="4b1234"&&entry["aircraft_type"]=="PC12"&&entry["callsign"]=="SCHOOL12"&&entry.size()==11);
 assert(entry["lat"].isNull()&&entry["lon"].isNull()&&entry["position"].isNull()&&entry["timestamp"].isNull());
 assert(!MissingReports(airline_files).submit_airline(unknown,"micro_360",true,now+3601,send,current));
 assert(MissingReports(airline_files).submit_airline(unknown,"micro_360",true,now+7*86400,send,current));
 auto known=unknown;known.airline_icao="SWR";Memory known_files;
 assert(!MissingReports(known_files).submit_airline(known,"micro_360",true,now,send,current));assert(known_files.values.empty());
 auto mapped=unknown;auto identity=std::make_shared<CatalogIdentity>();identity->airline_id="named:brand";mapped.catalog=identity;
 assert(!MissingReports(known_files).submit_airline(mapped,"micro_360",true,now,send,current));assert(known_files.values.empty());
 auto other=unknown;other.registration="HB-ABD";assert(airlines.submit_airline(other,"mini_800",true,now+61,send,current));
 assert(!airlines.submit_airline(unknown,"mini_800",true,now+62,send,current));
 Memory airline_failure;assert(!MissingReports(airline_failure).submit_airline(unknown,"micro_360",true,now,fail,current));
 previous=calls;assert(!MissingReports(airline_failure).submit_airline(unknown,"micro_360",true,now+3599,fail,current));assert(previous==calls);
 assert(MissingReports(airline_failure).submit_airline(unknown,"micro_360",true,now+3600,send,current));
 assert(!MissingReports(broken).submit_airline(unknown,"mini_800",true,now,send,current));
 enabled=false;Memory airline_cancel;assert(!MissingReports(airline_cancel).submit_airline(unknown,"mini_800",true,now,send,current));assert(airline_cancel.values.empty());enabled=true;
 Memory only_iata;unknown.registration.clear();unknown.airline_icao_hint.clear();
 assert(MissingReports(only_iata).submit_airline(unknown,"mini_800",true,now,send,current));assert(!deserializeJson(body,sent));assert(body["reports"][0]["key"]=="IATA:Z9|");
 unknown.airline_iata.clear();Memory no_identity;assert(!MissingReports(no_identity).submit_airline(unknown,"mini_800",true,now,send,current));
 unknown.registration="N123AA";unknown.vehicle=true;assert(!MissingReports(no_identity).submit_airline(unknown,"mini_800",true,now,send,current));
 // A full bounded deduplication ledger must not silence newly seen registrations.
 Memory full_airlines;JsonDocument full_state;
 for(unsigned i=0;i<256;++i)full_state[sha256("old-airline-"+std::to_string(i)).substr(0,24)]=now+7*86400+i;
 std::string full_encoded;serializeJson(full_state,full_encoded);assert(AtomicStore(full_airlines).save("missing-airlines",full_encoded,16384));
 Aircraft new_unknown;new_unknown.registration="N888HA";new_unknown.registration_country="United States";
 MissingReports saturated(full_airlines);
 assert(saturated.submit_airline(new_unknown,"mini_800",true,now,send,current));
 assert(!deserializeJson(body,sent));assert(body["reports"][0]["registration"]=="N888HA");
 assert(!deserializeJson(full_state,AtomicStore(full_airlines).load("missing-airlines",16384).data));
 assert(full_state.size()==256);
 assert(full_state[sha256("old-airline-0").substr(0,24)].isUnbound());
 assert(saturated.airline_status().entries==256&&saturated.airline_status().evictions==1&&saturated.airline_status().state=="Sent");
 assert(!MissingReports(full_airlines).submit_airline(new_unknown,"mini_800",true,now+61,send,current));
 Memory aircraft_files;MissingReports aircraft_reports(aircraft_files);Aircraft missing_type;
 missing_type.type_icao="ZZ99";missing_type.registration=" hb-abc ";missing_type.icao24="DO-NOT-SEND";missing_type.callsign="PRIVATE";
 assert(!aircraft_reports.submit_aircraft(missing_type,false,"mini_800",false,now,send,current));assert(aircraft_files.values.empty());
 assert(!aircraft_reports.submit_aircraft(missing_type,true,"mini_800",true,now,send,current));
 auto no_type=missing_type;no_type.type_icao.clear();assert(!aircraft_reports.submit_aircraft(no_type,false,"mini_800",true,now,send,current));
 assert(aircraft_reports.submit_aircraft(missing_type,false,"mini_800",true,now,send,current));assert(!deserializeJson(body,sent));
 assert(body["reports"][0]["category"]=="missing_aircraft"&&body["reports"][0]["key"]=="ZZ99"&&body["reports"][0]["registrations"][0]=="HB-ABC");
 assert(sent.find("DO-NOT-SEND")==std::string::npos&&sent.find("PRIVATE")==std::string::npos);
 assert(!MissingReports(aircraft_files).submit_aircraft(missing_type,false,"micro_360",true,now+3601,send,current));
 assert(MissingReports(aircraft_files).submit_aircraft(missing_type,false,"micro_360",true,now+7*86400,send,current));
 missing_type.registration="HB-ABD";assert(aircraft_reports.submit_aircraft(missing_type,false,"mini_800",true,now+61,send,current));
 Memory aircraft_failure;assert(!MissingReports(aircraft_failure).submit_aircraft(missing_type,false,"mini_800",true,now,fail,current));
 previous=calls;assert(!MissingReports(aircraft_failure).submit_aircraft(missing_type,false,"mini_800",true,now+3599,send,current));assert(calls==previous);
 assert(MissingReports(aircraft_failure).submit_aircraft(missing_type,false,"mini_800",true,now+3600,send,current));
 auto stale=missing_type;stale.seen_seconds=121;assert(!MissingReports(no_identity).submit_aircraft(stale,false,"micro_360",true,now,send,current));
 assert(!MissingReports(broken).submit_aircraft(missing_type,false,"micro_360",true,now,send,current));
 enabled=false;Memory no_consent;assert(!MissingReports(no_consent).submit_aircraft(missing_type,false,"mini_800",true,now,send,current));assert(no_consent.values.empty());enabled=true;
 for(const auto* product:{"mini_800","micro_360"}){
  Memory full_aircraft;JsonDocument ledger;
  for(unsigned i=0;i<256;++i)ledger[sha256("old-aircraft-"+std::to_string(i)).substr(0,24)]=now+7*86400+i;
  std::string encoded;serializeJson(ledger,encoded);assert(AtomicStore(full_aircraft).save("missing-aircraft",encoded,16384));
  MissingReports full_types(full_aircraft);
  assert(full_types.submit_aircraft(missing_type,false,product,true,now,send,current));
  assert(!deserializeJson(ledger,AtomicStore(full_aircraft).load("missing-aircraft",16384).data));
  assert(ledger.size()==256&&ledger[sha256("old-aircraft-0").substr(0,24)].isUnbound());
  assert(!MissingReports(full_aircraft).submit_aircraft(missing_type,false,product,true,now+61,send,current));
  auto another_type=missing_type;another_type.type_icao="ZZ98";
  assert(!full_types.submit_aircraft(another_type,false,product,true,now+1,send,current));
  assert(full_types.submit_aircraft(another_type,false,product,true,now+61,send,current));
  Memory full_liveries;ledger.clear();
  for(unsigned i=0;i<256;++i)ledger["A320|BAW|N"+std::to_string(i)]=now+7*86400+i;
  encoded.clear();serializeJson(ledger,encoded);assert(AtomicStore(full_liveries).save("missing-reports",encoded,16384));
  MissingReports full_images(full_liveries);missing.exact_missing=true;
  assert(full_images.submit("A320","BAW",missing,product,true,now,send,current,"N888HA"));
  assert(!deserializeJson(ledger,AtomicStore(full_liveries).load("missing-reports",16384).data));
  assert(ledger.size()==256&&ledger["A320|BAW|N0"].isUnbound());
  assert(!MissingReports(full_liveries).submit("A320","BAW",missing,product,true,now+61,send,current,"N888HA"));
  assert(!full_images.submit("A320","BAW",missing,product,true,now+1,send,current,"N888HB"));
  assert(full_images.submit("A320","BAW",missing,product,true,now+61,send,current,"N888HB"));
 }
 std::cout<<"Missing Livery, Airline and Aircraft report tests passed: consent, privacy, persistence, retry, corruption, deduplication, Micro and Mini."<<std::endl;
}
