#include "planeslate/setup.hpp"
#include "planeslate/night_mode.hpp"
#include "planeslate/network_identity.hpp"
#include "planeslate/wifi_roaming.hpp"
#include "planeslate/directory_files.hpp"
#include "planeslate/timezones.hpp"
#include "planeslate/place_search.hpp"
#include "planeslate/place_index.hpp"
#include <ArduinoJson.h>
#include <cstdlib>
#include <iostream>
#include <fstream>
#include <chrono>
#include <new>

// Observe transient C++ allocations during index warm-up, independently of the
// injected PSRAM allocations. A full-source SHA buffer must never reappear.
static bool observe_index_allocations=false;
static std::size_t index_peak_allocation=0;
static bool observe_health_allocations=false;
static std::size_t health_peak_allocation=0;
void* operator new(std::size_t size){if(observe_index_allocations&&size>index_peak_allocation)index_peak_allocation=size;if(observe_health_allocations&&size>health_peak_allocation)health_peak_allocation=size;if(auto p=std::malloc(size?size:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t size){return ::operator new(size);}
void operator delete(void* p)noexcept{std::free(p);}
void operator delete[](void* p)noexcept{std::free(p);}
void operator delete(void* p,std::size_t)noexcept{std::free(p);}
void operator delete[](void* p,std::size_t)noexcept{std::free(p);}

using namespace planeslate;
namespace {
unsigned checks = 0;
#define CHECK(x) do { ++checks; if (!(x)) { std::cerr << "Failed setup line " << __LINE__ << ": " << #x << '\n'; std::exit(1); } } while(false)
class MemoryFiles final : public Files {
public:
    std::map<std::string,std::string> data;
    bool fail = false;
    unsigned writes = 0;
    Blob read(const std::string& key,std::size_t limit) override { if (fail) return {ReadStatus::error,{}}; auto i=data.find(key); if(i==data.end()) return {}; return i->second.size()<=limit ? Blob{ReadStatus::ok,i->second}:Blob{ReadStatus::error,{}}; }
    std::unique_ptr<Reader> open(const std::string&) override { return {}; }
    bool write_sync(const std::string& key,const std::string& value) override { if(fail) return false; ++writes; data[key]=value;return true; }
    bool remove(const std::string& key) override { if(fail)return false;data.erase(key);return true; }
    bool list(std::vector<std::string>& out) override {out.clear();for(const auto& v:data)out.push_back(v.first);return !fail;}
};
class Network final : public SetupNetwork {
public:
    bool online=false, start_ok=true, connect_ok=true, scan_fail=false, scanning=false, phone=false;
    bool setup_client_active() const override {return phone;}
    Millis delay_ms=60000;
    bool station_only=false;std::string order;
    bool station_only_recovery() const override {return station_only;}
    Millis retry_delay() override {return delay_ms;}
    unsigned starts=0,stops=0,connects=0,scans=0,cancels=0;
    WifiScan scan(bool start) override { if(start)++scans;if(scanning)return {"scanning",{}};if(scan_fail)return {"failed",{},"Network list read failed"};return {"complete",{{"Home Wi-Fi",-70,true},{"Home Wi-Fi",-40,true},{"Guest",-60,false},{"",-10,false},{setup_ssid,-20,false},{"<test> \" &",-80,true}}}; }
    bool start_ap() override {++starts;return start_ok;}
    void stop_ap() override {++stops;order+='S';}
    bool connect(const Settings&) override {order+='C';++connects;online=false;return connect_ok;}
    void cancel_connect() override {++cancels;online=false;}
    bool connected() const override {return online;}
    std::string address() const override {return online?"192.168.1.42":"";}
};
std::string encoded(const JsonDocument& doc) {std::string result;serializeJson(doc,result);return result;}
const std::string configuration = R"({"ssid":"Test Wi-Fi","password":"test-password","open_network":false,"location_name":"Zurich, CH","latitude":47.3769,"longitude":8.5417,"timezone":"CET-1CEST,M3.5.0,M10.5.0/3","timezone_name":"Europe/Zurich","provider":"adsb_lol"})";
SetupRequest request(std::string path, std::string body = configuration) {
    return {"POST",std::move(path),std::move(body),{{"host","planeslate.local"},{"origin","http://planeslate.local"},{"content-type","application/json"},{"x-planeslate-request","test-nonce"}}};
}
void api_cases() {
    MemoryFiles files;AtomicStore atomic(files);SettingsStore store(atomic);Settings settings;Network network;Provisioning setup(network);
    SetupApi api(store,settings,setup,micro,"test-nonce");setup.begin(settings,ReadStatus::missing,0);
    unsigned firmware_calls=0;
    api.firmware_action=[&](const std::string&){++firmware_calls;return SetupResponse{200,"{}"};};
    auto firmware_request=request("/api/firmware-update","{\"op\":\"check\"}");
    firmware_request.headers["x-planeslate-request"]="wrong";
    CHECK(api.handle(firmware_request,0).status==403&&firmware_calls==0);
    firmware_request.headers["x-planeslate-request"]="test-nonce";
    CHECK(api.handle(firmware_request,0).status==200&&firmware_calls==1);
    api.maintenance_busy=[](){return true;};
    CHECK(api.handle(request("/api/restart","{}"),0).status==409);
    CHECK(api.handle(firmware_request,0).status==409);
    CHECK(api.handle(request("/api/firmware-update","{\"op\":\"status\"}"),0).status==200);
    api.maintenance_busy={};
    unsigned catalog_calls=0;api.catalog_action=[&](const std::string&){++catalog_calls;return SetupResponse{200,"{}"};};
    auto catalog_request=request("/api/catalog-update","{\"op\":\"check\"}");catalog_request.headers["x-planeslate-request"]="wrong";
    CHECK(api.handle(catalog_request,0).status==403&&catalog_calls==0);catalog_request.headers["x-planeslate-request"]="test-nonce";
    CHECK(api.handle(catalog_request,0).status==200&&catalog_calls==1);catalog_request.headers["origin"]="http://evil.example";
    CHECK(api.handle(catalog_request,0).status==403&&catalog_calls==1);
    unsigned all_calls=0;api.update_all_action=[&](const std::string&){++all_calls;return SetupResponse{200,"{}"};};
    unsigned content_calls=0;api.content_action=[&](const std::string&){++content_calls;return SetupResponse{200,"{}"};};
      settings.deferred_map_style="esri-streets";settings.deferred_esri_api_key="compat-test-key";
      CHECK(api.handle(request("/api/status"),0).body.find("compat-test-key")==std::string::npos);
      unsigned private_calls=0;api.private_livery_action=[&](const std::string&){++private_calls;return SetupResponse{200,"{\"ok\":true}"};};
      auto private_request=request("/api/private-livery","{\"op\":\"upload-start\"}");
      private_request.headers["x-planeslate-request"]="wrong";CHECK(api.handle(private_request,0).status==403&&private_calls==0);
      private_request.headers["x-planeslate-request"]="test-nonce";private_request.headers["origin"]="http://evil.example";CHECK(api.handle(private_request,0).status==403&&private_calls==0);
      private_request.headers["origin"]="http://planeslate.local";CHECK(api.handle(private_request,0).status==200&&private_calls==1);
      api.maintenance_busy=[](){return true;};CHECK(api.handle(private_request,0).status==409&&private_calls==1);api.maintenance_busy={};
      CHECK(api.device_action("/api/private-livery","{}",0).status==404);
      api.private_livery_types_action=[](){return SetupResponse{200,"{\"schema\":1,\"types\":[[\"C172\",\"Cessna 172\"]]}"};};
      CHECK(api.handle(request("/api/private-livery-types","{}"),0).status==200);
      CHECK(api.handle(request("/api/private-livery-types","{\"q\":\"C172\"}"),0).status==400);
    auto content_request=request("/api/content-update","{\"op\":\"check\"}");content_request.headers["x-planeslate-request"]="wrong";
    CHECK(api.handle(content_request,0).status==403&&content_calls==0);
    content_request.headers["x-planeslate-request"]="test-nonce";content_request.headers["origin"]="http://evil.example";
    CHECK(api.handle(content_request,0).status==403&&content_calls==0);
    content_request.headers["origin"]="http://planeslate.local";CHECK(api.handle(content_request,0).status==200&&content_calls==1);
    api.maintenance_busy=[](){return true;};CHECK(api.handle(content_request,0).status==409);
    CHECK(api.handle(request("/api/content-update","{\"op\":\"status\"}"),0).status==200);api.maintenance_busy={};
    auto all_request=request("/api/update-all","{\"op\":\"start\"}");all_request.headers["x-planeslate-request"]="wrong";
    CHECK(api.handle(all_request,0).status==403&&all_calls==0);all_request.headers["x-planeslate-request"]="test-nonce";
    CHECK(api.handle(all_request,0).status==200&&all_calls==1);
    all_request.headers["origin"]="http://evil.example";CHECK(api.handle(all_request,0).status==403&&all_calls==1);
    api.maintenance_busy=[](){return true;};
    CHECK(api.handle(request("/api/update-all","{\"op\":\"start\"}"),0).status==409);
    CHECK(api.handle(request("/api/update-all","{\"op\":\"status\"}"),0).status==200);
    api.maintenance_busy={};
    CHECK(setup.ap_active()&&network.starts==1);
    auto status=api.handle({"GET","/api/status",{},{{"host","planeslate.local"}}},0);
    api.diagnostics.sd="SD mounted"; api.diagnostics.traffic="Receiving local traffic"; api.diagnostics.today="Saved on SD";
    auto diagnostics=api.handle({"GET","/api/status",{},{{"host","planeslate.local"}}},0);
    CHECK(diagnostics.status==200&&diagnostics.body.find("SD mounted")!=std::string::npos);
    CHECK(diagnostics.body.find("Receiving local traffic")!=std::string::npos&&diagnostics.body.find("Saved on SD")!=std::string::npos);
    JsonDocument detail;CHECK(!deserializeJson(detail,diagnostics.body)&&detail["traffic_age_seconds"].isNull()&&!detail["livery_image_ready"].as<bool>());
    api.diagnostics.traffic_age_seconds=12;api.diagnostics.traffic_last_attempt_ok=true;
    api.diagnostics.selected_type="B789";api.diagnostics.selected_airline="IGO";
    auto measured=api.handle({"GET","/api/status",{},{{"host","planeslate.local"}}},0);
    CHECK(!deserializeJson(detail,measured.body)&&detail["traffic_age_seconds"]==12&&detail["traffic_last_attempt_ok"]==true);
    CHECK(detail["selected_type"]=="B789"&&detail["selected_airline"]=="IGO"&&!detail["livery_image_ready"].as<bool>());
    CHECK(status.status==200 && status.body.find("test-password")==std::string::npos);
    auto invalid=request("/api/settings");invalid.headers["host"]="attacker.example";CHECK(api.handle(invalid,0).status==403);
    invalid=request("/api/settings");invalid.headers["origin"]="http://attacker.example";CHECK(api.handle(invalid,0).status==403);
    invalid=request("/api/settings");invalid.headers.erase("x-planeslate-request");CHECK(api.handle(invalid,0).status==403);
    CHECK(files.writes==0);
    auto scan_request=request("/api/wifi-scan",R"({"start":true})");
    scan_request.headers.erase("x-planeslate-request");CHECK(api.handle(scan_request,0).status==403&&network.scans==0);
    CHECK(api.handle(request("/api/wifi-scan",R"({"start":"yes"})"),0).status==400);
    CHECK(api.handle({"GET","/api/wifi-scan",{},{{"host","planeslate.local"}}},0).status==405);
    auto scanned=api.handle(request("/api/wifi-scan",R"({"start":true})"),0);
    JsonDocument scan_doc;CHECK(scanned.status==200&&!deserializeJson(scan_doc,scanned.body)&&network.scans==1);
    CHECK(scan_doc["state"]=="complete"&&scan_doc["networks"].size()==3);
    CHECK(scan_doc["networks"][0]["ssid"]=="Home Wi-Fi"&&scan_doc["networks"][0]["rssi"]==-40);
    CHECK(scan_doc["networks"][1]["secured"]==false);
    CHECK(scan_doc["networks"][2]["ssid"]=="<test> \" &");
    CHECK(api.handle(request("/api/wifi-scan",R"({"start":false})"),0).status==200&&network.scans==1&&files.writes==0);
    CHECK(std::string(setup_url)=="http://192.168.4.1/");
    network.scan_fail=true;auto failed_scan=api.handle(request("/api/wifi-scan",R"({"start":false})"),0);
    CHECK(!deserializeJson(scan_doc,failed_scan.body)&&scan_doc["state"]=="failed"&&scan_doc["message"]=="Network list read failed");network.scan_fail=false;

    WifiScan many;for(int i=0;i<60;++i)many.networks.push_back({"Network"+std::to_string(i),-i,true});
    CHECK(normalized_scan(many).networks.size()==32);

    CHECK(api.handle(request("/api/settings",configuration+"garbage"),1).status==400);
    CHECK(api.handle(request("/api/settings"),10).status==200);
    CHECK(settings.auto_firmware_checks);
    CHECK(api.handle(request("/api/settings",R"({"auto_firmware_checks":false})"),10).status==200);
    CHECK(!settings.auto_firmware_checks&&api.device_status().body.find("\"auto_firmware_checks\":false")!=std::string::npos);
    CHECK(api.handle(request("/api/settings",R"({"auto_firmware_checks":"off"})"),10).status==400);
    Settings reloaded;std::string prefs;
    CHECK(encode_settings(settings,prefs)&&decode_settings(prefs,reloaded)&&!reloaded.auto_firmware_checks);
    const auto receiver_config=[&](const std::string& extra){return configuration.substr(0,configuration.size()-1)+extra+"}";};
    CHECK(api.handle(request("/api/settings",receiver_config(R"(,"receiver_mode":"hybrid","receiver_url":"http://192.168.1.50/skyaware/data/aircraft.json")")),10).status==200);
    CHECK(settings.receiver_mode=="hybrid"&&settings.receiver_url=="http://192.168.1.50/skyaware/data/aircraft.json");
    auto receiver_status=api.handle({"GET","/api/status",{},{{"host","planeslate.local"}}},10);
    CHECK(receiver_status.body.find("receiver_url")!=std::string::npos&&receiver_status.body.find("hybrid")!=std::string::npos);
    CHECK(api.handle(request("/api/settings",receiver_config(R"(,"receiver_mode":"only","receiver_url":"")")),10).status==400&&settings.receiver_mode=="hybrid");
    CHECK(api.handle(request("/api/settings",receiver_config(R"(,"receiver_mode":"only","receiver_url":"file:///tmp/test.json")")),10).status==400);
    CHECK(api.handle(request("/api/settings",receiver_config(R"(,"receiver_mode":true)")),10).status==400);
    CHECK(api.handle(request("/api/settings",receiver_config(R"(,"receiver_mode":"external","receiver_url":"")")),10).status==200);
    CHECK(api.handle(request("/api/settings",receiver_config(R"(,"adsb_enabled":false,"ogn_enabled":false)")),10).status==400);
    CHECK(api.handle(request("/api/settings",receiver_config(R"(,"adsb_enabled":false,"ogn_enabled":true,"ogn_source":"only","ogn_protocol":"nmea_udp","ogn_receiver":"0")")),10).status==400);
    CHECK(api.handle(request("/api/settings",receiver_config(R"(,"adsb_enabled":false,"ogn_enabled":true,"ogn_source":"only","ogn_protocol":"nmea_udp","ogn_receiver":"2000","flight_data_prefer_flarm":true,"ogn_merge":false)")),10).status==200);
    CHECK(!settings.adsb_enabled&&settings.ogn.enabled&&settings.ogn.source=="only"&&settings.ogn.protocol=="nmea_udp"&&settings.ogn.receiver=="2000"&&settings.ogn.prefer_flarm&&!settings.ogn.merge);
    CHECK(api.handle(request("/api/settings",receiver_config(R"(,"adsb_enabled":true,"ogn_enabled":false,"ogn_source":"external","flight_data_prefer_flarm":false,"ogn_merge":true)")),10).status==200);

    CHECK(api.handle(request("/api/settings",configuration.substr(0,configuration.size()-1)+R"(,"temperature_fahrenheit":true})"),10).status==200&&settings.temperature_fahrenheit);
    CHECK(api.handle(request("/api/settings",configuration.substr(0,configuration.size()-1)+R"(,"temperature_fahrenheit":"fahrenheit"})"),10).status==400&&settings.temperature_fahrenheit);
    CHECK(api.handle(request("/api/settings",configuration.substr(0,configuration.size()-1)+R"(,"temperature_fahrenheit":false})"),10).status==200&&!settings.temperature_fahrenheit);
    CHECK(api.handle(request("/api/settings",configuration.substr(0,configuration.size()-1)+R"(,"rain_radar_enabled":true,"rain_radar_opacity":65,"rain_radar_color":10})"),10).status==200&&settings.rain_radar_enabled&&settings.rain_radar_opacity==65&&settings.rain_radar_color==10);
    CHECK(api.handle(request("/api/settings",configuration.substr(0,configuration.size()-1)+R"(,"rain_radar_opacity":101})"),10).status==400&&settings.rain_radar_opacity==65);
    CHECK(api.handle(request("/api/settings",configuration.substr(0,configuration.size()-1)+R"(,"rain_radar_opacity":51})"),10).status==400&&settings.rain_radar_opacity==65);
    CHECK(api.handle(request("/api/settings",configuration.substr(0,configuration.size()-1)+R"(,"rain_radar_color":-1})"),10).status==400&&settings.rain_radar_color==10);
    Settings radar_saved;CHECK(store.load(radar_saved)==ReadStatus::ok&&radar_saved.rain_radar_opacity==65&&radar_saved.rain_radar_color==10);
    CHECK(api.handle({"GET","/api/status",{},{{"host","planeslate.local"}}},10).body.find("temperature_fahrenheit")!=std::string::npos);
    CHECK(network.connects==0&&settings.location_name=="Zurich, CH"&&settings.timezone_name=="Europe/Zurich");
    setup.tick(settings,759);CHECK(network.connects==0);setup.tick(settings,760);CHECK(network.connects==1&&setup.phase()=="connecting");
    setup.tick(settings,45759);CHECK(network.cancels==0);
    setup.tick(settings,45760);CHECK(setup.ap_active()&&setup.phase()=="setup"&&network.cancels==1);
    setup.tick(settings,45761);CHECK(network.cancels==1);
    network.online=true;setup.tick(settings,46000);CHECK(setup.phase()=="online"&&setup.ap_active());
    setup.tick(settings,105999);CHECK(setup.ap_active());setup.tick(settings,106000);CHECK(!setup.ap_active()&&network.stops==1);
    status=api.handle({"GET","/api/status",{},{{"host","192.168.1.42"}}},106000);
    CHECK(status.status==200&&status.body.find("test-password")==std::string::npos&&status.body.find("password_saved")!=std::string::npos);
    Settings loaded;CHECK(store.load(loaded)==ReadStatus::ok&&loaded.password=="test-password");
    std::string old_schema; CHECK(encode_settings(loaded,old_schema)); JsonDocument old;
    CHECK(!deserializeJson(old,old_schema));old["schema"]=1;old.remove("timezone");old.remove("timezone_name");old.remove("location_name");
    Settings migrated;CHECK(decode_settings(encoded(old),migrated)&&migrated.password==loaded.password&&migrated.location&&migrated.timezone.empty());
    JsonDocument patch;CHECK(!deserializeJson(patch,configuration));patch.remove("password");
    CHECK(api.handle(request("/api/settings",encoded(patch)),107000).status==200&&settings.password=="test-password");
    setup.tick(settings,107900);CHECK(setup.phase()=="online"&&network.connects==1);
    patch["ssid"]="Different network";CHECK(api.handle(request("/api/settings",encoded(patch)),108000).status==400&&settings.ssid=="Test Wi-Fi");
    patch["open_network"]=true;CHECK(api.handle(request("/api/settings",encoded(patch)),109000).status==200&&settings.password.empty());
    patch["latitude"]=91;CHECK(api.handle(request("/api/settings",encoded(patch)),110000).status==400);
    patch["latitude"]=47;patch["timezone_name"]="Europe/London";CHECK(api.handle(request("/api/settings",encoded(patch)),110000).status==400);
    patch["timezone_name"]="Europe/Zurich";patch["unknown"]=true;CHECK(api.handle(request("/api/settings",encoded(patch)),110000).status==400);
    files.fail=true;CHECK(api.handle(request("/api/settings"),111000).status==503);files.fail=false;
    CHECK(api.handle(request("/api/settings"),112000).status==409);
    CHECK(api.handle(request("/api/reset","{}"),112000).status==400&&!files.data.empty());
    CHECK(api.handle(request("/api/reset",R"({"confirm":"RESET"})"),112000).status==200&&files.data.empty()&&settings.ssid.empty());
    CHECK(!api.restart_due(112999)&&api.restart_due(113000));
    CHECK(api.handle(request("/api/settings"),113000).status==409);
    CHECK(setup_qr_svg().find("shape-rendering=\"crispEdges\"")!=std::string::npos);
}
void status_memory_cases(){
    MemoryFiles files;AtomicStore atomic(files);SettingsStore store(atomic);Settings settings;Network network;Provisioning provisioning(network);
    SetupApi api(store,settings,provisioning,micro,"test-nonce");
    unsigned extensions=0,observations=0;
    api.status_extension=[&](JsonObject status){++extensions;status["place_search_mode"]="indexed";status["network_diagnostics"]["internal_free"]=64000;};
    api.status_observer=[&](){CHECK(extensions>observations);++observations;};
    const auto response=api.handle({"GET","/api/status",{},{{"host","planeslate.local"}}},0);
    JsonDocument doc;CHECK(response.status==200&&!deserializeJson(doc,response.body));
    CHECK(doc["product_id"]=="micro_360"&&doc["request_key"]=="test-nonce");
    CHECK(doc["place_search_mode"]=="indexed"&&doc["network_diagnostics"]["internal_free"]==64000);
    CHECK(extensions==1&&observations==1);
    const auto usb=api.usb_preferences(R"({"id":1,"op":"setup","path":"/api/status"})");
    CHECK(usb&&!deserializeJson(doc,*usb));CHECK(doc["body"]["network_diagnostics"]["internal_free"]==64000);
    CHECK(doc["body"]["request_key"].isNull()&&usb->find("test-nonce")==std::string::npos);CHECK(extensions==2&&observations==2);
    api.status_extension=[](JsonObject status){status["oversized"]=std::string(256*1024,'x');};
    const auto failed=api.handle({"GET","/api/status",{},{{"host","planeslate.local"}}},0);
    CHECK(failed.status==503&&!deserializeJson(doc,failed.body));CHECK(doc["error"]=="Status unavailable: insufficient memory");CHECK(observations==2);
}
void health_cases(){
    CHECK(sizeof(SystemHealth)<4096);
    SystemHealth health;HealthFacts facts;facts.configured=facts.configuration_valid=facts.location_valid=facts.timezone_valid=facts.map_valid=true;
    health.automatic_trigger(AuditTrigger::first_run);health.update(facts);CHECK(!health.audited());
    facts.requests=1;facts.uptime=1000;health.update(facts);CHECK(!health.audited());
    facts.uptime=90000;facts.wifi=facts.ip=facts.time_synced=facts.gateway_configured=facts.dns_configured=true;facts.requests=1;facts.http=200;facts.traffic_sampled=facts.traffic_valid=true;facts.aircraft=0;
    facts.data_age_seconds=0;facts.heap_free=64000;facts.heap_minimum=50000;facts.heap_largest=32000;
    facts.psram_total=8000000;facts.chip_revision=0;facts.chip_compatible=facts.display_ready=facts.touch_ready=true;
    facts.storage.measured=facts.storage.mounted=facts.storage.files_readable=facts.storage.aircraft_catalog=facts.storage.airline_catalog=facts.storage.livery_manifest=true;
    facts.storage.asset_version="1.0.21";facts.storage.catalog_version="1.0.21";facts.storage.free_bytes=100000000;
    health.update(facts);CHECK(health.audited());
    JsonDocument doc;CHECK(!deserializeJson(doc,health.json(micro,true)));CHECK(doc["audit"]["trigger"]=="first_run");CHECK(doc["adsb"]["aircraft_count"]==0);CHECK(doc["adsb"]["valid_response"]==true);
    auto status=[&](const char* id){for(const auto& row:health.checks())if(std::string(row.id)==id)return row.status;return CheckStatus::not_applicable;};
    CHECK(status("provider_data")==CheckStatus::pass);CHECK(status("gateway")==CheckStatus::not_tested);CHECK(status("dns")==CheckStatus::not_tested);CHECK(status("asset_integrity")==CheckStatus::not_tested);CHECK(status("memory")==CheckStatus::pass);
    CHECK(doc["device"]["configuration_schema"]==2);CHECK(doc["storage"]["cache_bytes"].isNull());
    CHECK(doc["display"]["night_mode"].isNull());CHECK(doc["display"]["night_enabled"].isNull());
    SystemHealth night_health;facts.night_enabled=true;facts.night_time_valid=true;
    for(auto behavior:{NightBehavior::off,NightBehavior::dim,NightBehavior::sleep,NightBehavior::clock}){
        facts.night_mode=facts.night_scheduled=behavior;night_health.update(facts);
        for(bool exported:{false,true}){
            CHECK(!deserializeJson(doc,night_health.json(micro,exported)));
            CHECK(doc["display"]["night_mode"]==night_behavior_name(behavior));
            CHECK(doc["display"]["night_scheduled"]==night_behavior_name(behavior));
            CHECK(doc["display"]["night_enabled"]==true);CHECK(doc["display"]["night_time_valid"]==true);
        }
    }
    facts.night_mode=NightBehavior::dim;facts.night_scheduled=NightBehavior::sleep;night_health.update(facts);
    CHECK(!deserializeJson(doc,night_health.json(micro,true)));CHECK(doc["display"]["night_mode"]=="dim");CHECK(doc["display"]["night_scheduled"]=="sleep");
    CHECK(doc["memory"]["minimum_kind"]=="sum_of_region_low_watermarks");
    facts.provider_history.count=1;
    auto& attempt=facts.provider_history.attempts[0];attempt.phase=ConnectionPhase::dns;
    attempt.http=-1;attempt.at_ms=89000;attempt.dns_ms=5000;attempt.internal_free=64000;
    SystemHealth diagnostic;diagnostic.update(facts);CHECK(!deserializeJson(doc,diagnostic.json(micro,true)));
    CHECK(doc["adsb"]["recent_attempts"].size()==1);
    CHECK(doc["adsb"]["recent_attempts"][0]["phase"]=="dns");
    CHECK(doc["adsb"]["recent_attempts"][0]["internal_free_before"]==64000);
    CHECK(doc["memory"]["sampled_minimum_bytes"]==64000);CHECK(doc["memory"]["sampled_minimum_at_ms"]==90000);
    // A tiny sum of regional minima is not a simultaneous free-heap measurement.
    facts.heap_minimum=528;facts.uptime=90500;health.update(facts);
    health.observe_memory(44000,90600,MemorySamplePhase::web_status);
    health.observe_memory(58000,90700,MemorySamplePhase::periodic);
    CHECK(!deserializeJson(doc,health.json(micro,true)));CHECK(doc["memory"]["minimum_bytes"]==528);
    CHECK(doc["memory"]["sampled_minimum_bytes"]==44000);CHECK(doc["memory"]["sampled_minimum_at_ms"]==90600);CHECK(doc["memory"]["sampled_minimum_phase"]=="web_status");CHECK(doc["memory"]["sample_count"]==4);
    facts.heap_minimum=50000;
    facts.heap_largest=7000;facts.data_age_seconds=91;facts.uptime=91000;health.update(facts);health.run(AuditTrigger::manual);
    CHECK(status("memory")==CheckStatus::fail);CHECK(status("data_freshness")==CheckStatus::warning);
    facts.http=429;facts.traffic_valid=false;facts.uptime=92000;health.update(facts);health.run(AuditTrigger::manual);
    CHECK(status("provider")==CheckStatus::warning);CHECK(status("provider_data")==CheckStatus::not_tested);
    facts.http=200;health.update(facts);health.run(AuditTrigger::manual);CHECK(status("provider_data")==CheckStatus::fail);
    facts.uptime=93000;health.update(facts);CHECK(!deserializeJson(doc,health.json(micro)));CHECK(doc["audit"]["at_ms"]==92000);
    facts.storage.asset_version="1.0.22";facts.maintenance=true;health.update(facts);CHECK(!deserializeJson(doc,health.json(micro)));CHECK(doc["audit"]["trigger"]=="manual");
    facts.maintenance=false;health.update(facts);CHECK(!deserializeJson(doc,health.json(micro)));CHECK(doc["audit"]["trigger"]=="asset_update");
    facts.uptime+=1000;facts.asset_update_state=2;facts.maintenance=true;health.update(facts);
    facts.uptime+=1000;facts.asset_update_state=3;facts.maintenance=false;health.update(facts);CHECK(!deserializeJson(doc,health.json(micro)));CHECK(doc["audit"]["at_ms"]==facts.uptime);
    for(unsigned i=0;i<40;++i){facts.uptime+=1000;facts.wifi=!facts.wifi;health.update(facts);}
    CHECK(!deserializeJson(doc,health.json(mini,true)));CHECK(doc["events"].size()==16);CHECK(doc["device"]["product"]=="mini_800");
    // Fill every retained provider attempt and event, then measure actual C++
    // response-buffer allocations. A return to the old 32-KiB reserve must fail.
    facts.provider_history.count=facts.provider_history.attempts.size();
    for(auto& attempt:facts.provider_history.attempts){attempt.at_ms=UINT32_MAX;attempt.duration_ms=UINT32_MAX;attempt.http=-1;attempt.tls=-32768;attempt.internal_free=UINT32_MAX;attempt.internal_largest=UINT32_MAX;}
    health.update(facts);std::ofstream memory_report("health-memory.json");memory_report<<"[";bool first=true;
    for(const auto* product:{&micro,&mini})for(bool exported:{false,true}){
        health_peak_allocation=0;observe_health_allocations=true;const auto wire=health.json(*product,exported);observe_health_allocations=false;
        CHECK(wire.size()<16384);CHECK(health_peak_allocation<16384);
        CHECK(!deserializeJson(doc,wire));CHECK(doc["adsb"]["recent_attempts"].size()==8);CHECK(doc["events"].size()==16);
        CHECK(doc["device"]["product"]==product->id);CHECK(doc["display"]["night_enabled"]==true);
        if(!first)memory_report<<",";first=false;
        memory_report<<"{\"product\":\""<<product->id<<"\",\"export\":"<<(exported?"true":"false")<<",\"body_bytes\":"<<wire.size()<<",\"largest_cpp_allocation_bytes\":"<<health_peak_allocation<<",\"previous_reserved_bytes\":32768}";
    }
    memory_report<<"]";
    facts.storage.asset_version="https://SSID-password.example/47.3769?token=secret";facts.storage.catalog_version="PRIVATE_TOKEN";health.update(facts);
    const auto safe=health.json(micro,true);CHECK(safe.find("SSID")==std::string::npos&&safe.find("PRIVATE_TOKEN")==std::string::npos&&safe.find("47.3769")==std::string::npos);
    facts.uptime=0;facts.requests=0;facts.traffic_sampled=false;health.update(facts);CHECK(!health.audited());CHECK(!deserializeJson(doc,health.json(micro)));CHECK(doc["events"].size()==1);
    CHECK(doc["memory"]["sampled_minimum_bytes"]==64000);CHECK(doc["memory"]["sampled_minimum_at_ms"]==0);CHECK(doc["memory"]["sample_count"]==1);
    SystemHealth empty_health;CHECK(!deserializeJson(doc,empty_health.json(micro)));CHECK(doc["memory"]["sampled_minimum_bytes"].isNull());CHECK(doc["memory"]["sampled_minimum_at_ms"].isNull());CHECK(doc["memory"]["sampled_minimum_phase"].isNull());
    MemoryFiles files;AtomicStore atomic(files);SettingsStore store(atomic);Settings settings;Network network;Provisioning provisioning(network);SetupApi api(store,settings,provisioning,micro,"test-nonce");
    CHECK(api.handle(request("/api/settings"),0).status==200);settings.carto_api_key="private-api-key";const auto writes=files.writes,connects=network.connects;
    api.health.update(facts);auto export_request=request("/api/health","{\"op\":\"export\"}");
    for(const auto* field:{"host","origin","x-planeslate-request"}){auto bad=export_request;bad.headers[field]="untrusted";CHECK(api.handle(bad,0).status==403);}
    auto bad=export_request;bad.method="GET";CHECK(api.handle(bad,0).status==405);
    CHECK(api.handle(request("/api/health","{\"op\":\"reset\"}"),0).status==400);CHECK(api.handle(request("/api/health","{\"op\":\"export\",\"include_secrets\":true}"),0).status==400);
    const auto exported=api.handle(export_request,0);CHECK(exported.status==200);CHECK(!deserializeJson(doc,exported.body));CHECK(doc["kind"]=="planeslate-diagnostics");
    for(const auto* secret:{"test-password","test-nonce","Test Wi-Fi","private-api-key","47.3769","8.5417","Zurich, CH","latitude","longitude","request_key","ssid","hostname","callsign","registration"})CHECK(exported.body.find(secret)==std::string::npos);
    CHECK(files.writes==writes&&network.connects==connects);CHECK(api.handle(request("/api/health","{\"op\":\"audit\"}"),0).status==200);CHECK(api.health.audited());
}
void airport_category_settings_cases(){
    for(const auto product:{micro,mini,plus}){
        MemoryFiles files;AtomicStore atomic(files);SettingsStore store(atomic);Settings settings;Network network;Provisioning provisioning(network);
        SetupApi api(store,settings,provisioning,product,"test-nonce");provisioning.begin(settings,ReadStatus::missing,0);
        JsonDocument config;CHECK(!deserializeJson(config,configuration));
        auto flags=config["airport_categories"].to<JsonArray>();for(unsigned i=0;i<7;++i)flags.add(i%2==0);
        CHECK(api.handle(request("/api/settings",encoded(config)),0).status==200);
        Settings restored;CHECK(store.load(restored)==ReadStatus::ok);
        for(unsigned i=0;i<7;++i)CHECK(restored.airport_categories[i]==(i%2==0));
        JsonDocument status;CHECK(!deserializeJson(status,api.handle({"GET","/api/status",{},{{"host","planeslate.local"}}},0).body));
        CHECK(status["airport_categories"].size()==7&&status["airport_categories"][1]==false);
        config["show_airports"]=false;CHECK(api.handle(request("/api/settings",encoded(config)),0).status==200);
        CHECK(store.load(restored)==ReadStatus::ok&&!restored.show_airports&&!restored.airport_categories[1]);
        const auto writes=files.writes;
        config["mode"]="airport";config["airport_mode_code"]="LSZH";
        CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==writes);
        config.remove("mode");config.remove("airport_mode_code");
        flags[2]="true";CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==writes);flags[2]=true;
        flags.remove(6);CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==writes);
        std::string wire;CHECK(encode_settings(restored,wire));JsonDocument old;CHECK(!deserializeJson(old,wire));old.remove("airport_categories");
        CHECK(decode_settings(encoded(old),restored));for(unsigned i=0;i<7;++i)CHECK(restored.airport_categories[i]==(i<2));
        old["airport_categories"]=nullptr;CHECK(!decode_settings(encoded(old),restored));
        auto empty=old["airport_categories"].to<JsonArray>();for(unsigned i=0;i<7;++i)empty.add(false);
        CHECK(decode_settings(encoded(old),restored));for(bool enabled:restored.airport_categories)CHECK(!enabled);
    }
}
void interaction_settings_cases(){
    MemoryFiles files;AtomicStore atomic(files);SettingsStore store(atomic);Settings settings;Network network;Provisioning provisioning(network);
    SetupApi api(store,settings,provisioning,mini,"test-nonce");provisioning.begin(settings,ReadStatus::missing,0);
    JsonDocument config;CHECK(!deserializeJson(config,configuration));
    config["mode"]="tracking";config["tracking_flight"]="LX2806";config["brightness"]=35;config["screen_rotation"]=90;
    config["tracking_radius_km"]=75;config["tracking_show_other_aircraft"]=true;
    config["clock_enabled"]=true;config["clock_duration"]=15;config["clock_style"]="analog";config["clock_permanent"]=true;
    config["night_enabled"]=true;config["night_start"]="22:30";config["night_end"]="06:15";config["night_behavior"]="clock";config["night_brightness"]=7;
    config["clock_24h"]=false;config["clock_date"]=false;config["clock_weekday"]=false;config["clock_seconds"]=true;
    config["imperial"]=true;config["speed_knots"]=false;config["auto_rotate"]=true;config["show_ground"]=true;
    auto selected=config["screen_enabled"].to<JsonArray>();selected.add(false);selected.add(true);selected.add(false);
    auto durations=config["screen_seconds"].to<JsonArray>();durations.add(1);durations.add(12);durations.add(120);
    auto tracking_selected=config["tracking_screen_enabled"].to<JsonArray>();tracking_selected.add(true);tracking_selected.add(false);tracking_selected.add(true);
    auto tracking_durations=config["tracking_screen_seconds"].to<JsonArray>();tracking_durations.add(10);tracking_durations.add(20);tracking_durations.add(30);
    CHECK(api.handle(request("/api/settings",encoded(config)),0).status==200);
    Settings display_restored;CHECK(store.load(display_restored)==ReadStatus::ok);
    CHECK(display_restored.mode==Mode::tracking&&display_restored.tracking_flight=="LX2806"&&display_restored.brightness==35&&display_restored.screen_rotation==90);
    CHECK(display_restored.imperial&&!display_restored.speed_knots&&display_restored.show_ground);
    CHECK(static_cast<unsigned>(display_restored.tracking_radius)==75&&display_restored.tracking_show_other_aircraft);
    CHECK(settings.radius==Radius::normal); // Tracking radius never changes the home radar.
    CHECK(display_restored.clock_enabled&&display_restored.clock_permanent&&display_restored.clock_duration==15&&display_restored.clock_style=="analog");
    CHECK(!display_restored.clock_24h&&!display_restored.clock_date&&!display_restored.clock_weekday&&display_restored.clock_seconds);
    CHECK(display_restored.screen_enabled==settings.screen_enabled&&display_restored.screen_seconds==settings.screen_seconds&&display_restored.tracking_screen_seconds[2]==30);
    JsonDocument display_status;CHECK(!deserializeJson(display_status,api.handle({"GET","/api/status",{},{{"host","planeslate.local"}}},0).body));
    CHECK(display_status["mode"]=="tracking"&&display_status["brightness"]==35&&display_status["screen_enabled"][0]==false&&display_status["tracking_screen_seconds"][2]==30);
    const auto before_display=files.writes;
    CHECK(display_status["night_enabled"]==true&&display_status["night_start"]=="22:30"&&display_status["night_end"]=="06:15"&&display_status["night_behavior"]=="clock"&&display_status["night_brightness"]==7);
    CHECK(display_restored.night.enabled&&display_restored.night.start==1350&&display_restored.night.end==375&&display_restored.night.behavior==NightBehavior::clock&&display_restored.night.brightness==7);
    config["night_enabled"]="true";CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==before_display);config["night_enabled"]=true;
    for(const auto invalid:{"24:00","12:60","1:00","","22:30x"}){
        config["night_start"]=invalid;CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==before_display);
    }config["night_start"]="22:30";
    config["night_end"]="22:30";CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==before_display);config["night_end"]="06:15";
    config["night_brightness"]=101;CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==before_display);config["night_brightness"]=7;
    config["night_behavior"]="deep_sleep";CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==before_display);config["night_behavior"]="clock";
    CHECK(display_status["tracking_radius_km"]==75&&display_status["tracking_show_other_aircraft"]==true);
    CHECK(display_status["clock_style"]=="analog"&&display_status["clock_duration"]==15&&display_status["clock_permanent"]==true);
    config["clock_duration"]=0;CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==before_display);config["clock_duration"]=15;
    config["clock_style"]="broken";CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==before_display);config["clock_style"]="analog";
    config["clock_enabled"]="true";CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==before_display);config["clock_enabled"]=true;
    config["tracking_radius_km"]=15;CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==before_display);config["tracking_radius_km"]=75;
    config["tracking_show_other_aircraft"]="true";CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==before_display);config["tracking_show_other_aircraft"]=true;
    config["clock_enabled"]=false;config["screen_enabled"][1]=false;CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==before_display);config["screen_enabled"][1]=true;config["clock_enabled"]=true;
    config["screen_seconds"][0]=0;CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==before_display);config["screen_seconds"][0]=1;
    config["brightness"]=101;CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==before_display);config["brightness"]=35;
    config["screen_rotation"]=45.01;CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==before_display);config["screen_rotation"]=90;
    for(double angle:{0.5,90.1,359.9}){
        JsonDocument rotation_input=config;rotation_input["screen_rotation"]=angle;
        CHECK(api.handle(request("/api/settings",encoded(rotation_input)),0).status==200);
        CHECK(std::abs(settings.screen_rotation-angle)<1e-8);
        auto rotation_get=request("/api/status");rotation_get.method="GET";rotation_get.body.clear();
        JsonDocument rotation_status;CHECK(!deserializeJson(rotation_status,api.handle(rotation_get,0).body));
        CHECK(std::abs(rotation_status["screen_rotation"].as<double>()-angle)<0.00005);
    }
    CHECK(api.device_action("/api/settings",R"({"screen_rotation":0.7})",0).status==200);
    CHECK(settings.screen_rotation==0.7);
    Settings rotation_saved;CHECK(store.load(rotation_saved)==ReadStatus::ok&&rotation_saved.screen_rotation==0.7);
    config["clock_enabled"]=false;config["tracking_screen_enabled"][0]=false;config["tracking_screen_enabled"][2]=false;CHECK(api.handle(request("/api/settings",encoded(config)),0).status==200);config["tracking_screen_enabled"][0]=true;config["clock_enabled"]=true;
    config["mode"]="local";config["tracking_flight"]="";CHECK(api.handle(request("/api/settings",encoded(config)),0).status==200);
    config["mode"]="tracking";CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400);config["mode"]="local";
    JsonDocument old_display;std::string display_wire;CHECK(encode_settings(settings,display_wire));CHECK(!deserializeJson(old_display,display_wire));
    for(const char* key:{"mode","tracking_flight","screen_enabled","tracking_screen_enabled","tracking_screen_seconds","tracking_radius_km","tracking_show_other_aircraft"})old_display.remove(key);
    CHECK(decode_settings(encoded(old_display),display_restored)&&display_restored.mode==Mode::local&&display_restored.screen_enabled[0]&&display_restored.tracking_screen_enabled[2]);
    CHECK(display_restored.tracking_radius==Radius::far&&!display_restored.tracking_show_other_aircraft);
    for(const char* key:{"clock_enabled","clock_permanent","clock_24h","clock_date","clock_weekday","clock_seconds","clock_style","clock_duration"})old_display.remove(key);
    CHECK(decode_settings(encoded(old_display),display_restored)&&!display_restored.clock_enabled&&!display_restored.clock_permanent&&display_restored.clock_24h&&display_restored.clock_date&&display_restored.clock_weekday&&!display_restored.clock_seconds&&display_restored.clock_duration==10&&display_restored.clock_style=="split-flap");
    for(const char* key:{"night_enabled","night_start","night_end","night_behavior","night_brightness"})old_display.remove(key);
    CHECK(decode_settings(encoded(old_display),display_restored)&&!display_restored.night.enabled&&display_restored.night.start==1320&&display_restored.night.end==420&&display_restored.night.behavior==NightBehavior::dim&&display_restored.night.brightness==10);
    old_display["night_enabled"]="true";CHECK(!decode_settings(encoded(old_display),display_restored));old_display.remove("night_enabled");
    old_display["night_start"]="07:00";CHECK(!decode_settings(encoded(old_display),display_restored));old_display.remove("night_start");
    old_display["night_behavior"]=nullptr;CHECK(!decode_settings(encoded(old_display),display_restored));old_display.remove("night_behavior");
    config["map_touch_enabled"]=false;config["map_return_seconds"]=15;config["aircraft_selection"]="interesting";
    config["altitude_filter_enabled"]=true;config["altitude_filter_min_m"]=-100;config["altitude_filter_max_m"]=5000;
    config["custom_interests"]=true;CHECK(api.handle(request("/api/settings",encoded(config)),0).status==200&&settings.interest.custom_interests);
    config["custom_interests"]="yes";CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400);
    config["custom_interests"]=false;CHECK(api.handle(request("/api/settings",encoded(config)),0).status==200&&!settings.interest.custom_interests);
      config["show_special_highlights"]=false;config["special_aircraft_priority"]="high";
    config["look_outside_enabled"]=false;config["look_outside_distance_km"]=5;config["look_outside_altitude_m"]=2000;config["interest_enabled"]=false;config["radius_km"]=75;
    CHECK(api.handle(request("/api/settings",encoded(config)),0).status==200);
    CHECK(!settings.map_touch_enabled&&settings.map_return_seconds==15&&settings.aircraft_selection==SelectionMode::interesting&&static_cast<unsigned>(settings.radius)==75);
    CHECK(!settings.interest.enabled&&!settings.interest.look_outside&&settings.interest.look_distance_km==5&&settings.interest.look_altitude_m==2000);
      CHECK(!settings.interest.special_highlights&&settings.interest.special_priority==SpecialPriority::high);
      config["special_aircraft_priority"]="unlimited";CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400);config["special_aircraft_priority"]="high";
      config["show_special_highlights"]="yes";CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400);config["show_special_highlights"]=false;
    JsonDocument status;CHECK(!deserializeJson(status,api.handle({"GET","/api/status",{},{{"host","planeslate.local"}}},0).body));
    CHECK(status["map_touch_enabled"]==false&&status["map_return_seconds"]==15&&status["aircraft_selection"]=="interesting");
    CHECK(status["altitude_filter_enabled"]==true&&status["altitude_filter_min_m"]==-100&&status["altitude_filter_max_m"]==5000);
    Settings restored;CHECK(store.load(restored)==ReadStatus::ok&&restored.interest.look_distance_km==5);
    CHECK(restored.altitude_filter==settings.altitude_filter);
    config["look_outside_mode"]="type_airline";config["look_outside_airlines"].to<JsonArray>().add("SWR");
    config["look_outside_families"].to<JsonArray>().add("B747");config["look_outside_types"].to<JsonArray>().add("BCS3");
    config["look_outside_categories"].to<JsonArray>().add("large");
    CHECK(api.handle(request("/api/settings",encoded(config)),0).status==200&&settings.interest.look_mode==LookMode::custom_selection);
    CHECK(store.load(restored)==ReadStatus::ok&&restored.interest.look_airlines==std::vector<std::string>{"SWR"});
    CHECK(!deserializeJson(status,api.handle({"GET","/api/status",{},{{"host","planeslate.local"}}},0).body));
    CHECK(status["product_id"]=="mini_800");
    CHECK(status["look_outside_mode"]=="custom"&&status["look_outside_families"][0]=="B747");
    auto rejected=[&](){auto before=files.writes;CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==before&&settings.interest.look_airlines==std::vector<std::string>{"SWR"});};
    config["look_outside_mode"]="unknown";rejected();config["look_outside_mode"]="type_airline";
    config["look_outside_types"]=nullptr;rejected();config["look_outside_types"].to<JsonArray>().add("BCS3");
    config["look_outside_airlines"].add("SWR");rejected();config["look_outside_airlines"].to<JsonArray>().add("swr");rejected();
    auto many=config["look_outside_airlines"].to<JsonArray>();for(unsigned i=0;i<65;++i)many.add("SWR");rejected();
    config["look_outside_airlines"].to<JsonArray>().add("SWR");
    config["look_outside_families"].to<JsonArray>().add("Unknown");rejected();config["look_outside_families"].to<JsonArray>().add("B747");
    CHECK(api.handle(request("/api/settings"),0).status==200&&settings.interest.look_mode==LookMode::custom_selection&&settings.interest.look_families==std::vector<std::string>{"B747"});
    config["look_outside_mode"]="custom";auto groups=config["look_outside_categories"].to<JsonArray>();
    for(const char* group:{"large","business","special","helicopters","balloons"})groups.add(group);
    CHECK(api.handle(request("/api/settings",encoded(config)),0).status==200&&settings.interest.look_categories.size()==5);
    CHECK(store.load(restored)==ReadStatus::ok&&restored.interest.look_categories==settings.interest.look_categories);
    groups.add("unknown");rejected();config["look_outside_categories"].to<JsonArray>().add("helicopters");
    CHECK(api.handle(request("/api/settings",encoded(config)),0).status==200);
    const auto writes=files.writes;
    config["altitude_filter_min_m"]=5001;
    CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==writes);
    config["altitude_filter_min_m"]=-100;
    config["map_return_seconds"]=2;CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400&&files.writes==writes);config["map_return_seconds"]=15;
    config["look_outside_altitude_m"]="low";CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400);config["look_outside_altitude_m"]=2000;
    config["aircraft_selection"]="random";CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400);config["aircraft_selection"]="interesting";
    config["map_touch_enabled"]="true";CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400);config["map_touch_enabled"]=false;
    CHECK(api.handle(request("/api/settings"),0).status==200&&settings.map_return_seconds==15&&settings.aircraft_selection==SelectionMode::interesting); // old clients preserve preferences
    config["screen_enabled"][0]=false;config["screen_enabled"][1]=false;config["screen_enabled"][2]=false;
    config["clock_enabled"]=false;config["sky_enabled"]=true;config["sky_rotate"]=true;
    CHECK(api.handle(request("/api/settings",encoded(config)),0).status==200);
    CHECK(store.load(restored)==ReadStatus::ok&&restored.sky_enabled&&!restored.screen_enabled[0]);
    config["sky_rotate"]=false;CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400);
    config["sky_rotate"]=true;SetupApi micro_api(store,settings,provisioning,micro,"test-nonce");
    CHECK(micro_api.handle(request("/api/settings",encoded(config)),0).status==400);
    config["clock_enabled"]=true;CHECK(micro_api.handle(request("/api/settings",encoded(config)),0).status==200);
}
void preference_cases() {
    MemoryFiles files;AtomicStore atomic(files);SettingsStore store(atomic);Settings settings;Network network;Provisioning setup(network);
    SetupApi api(store,settings,setup,mini,"test-nonce");setup.begin(settings,ReadStatus::missing,0);
    CHECK(settings.language=="en"&&!settings.missing_reporting);
    JsonDocument doc;deserializeJson(doc,configuration);doc["language"]="de";doc["missing_reporting"]=true;
    CHECK(api.handle(request("/api/settings",encoded(doc)),0).status==200);
    Settings restored;CHECK(store.load(restored)==ReadStatus::ok&&restored.language=="de"&&restored.missing_reporting);
    // Older clients must preserve both choices on Wi-Fi/location saves.
    CHECK(api.handle(request("/api/settings"),1).status==200&&settings.language=="de"&&settings.missing_reporting);
    for(const char* bad:{"fr","", "DE"}){doc["language"]=bad;CHECK(api.handle(request("/api/settings",encoded(doc)),2).status==400&&settings.language=="de");}
    doc["language"]="en";doc["missing_reporting"]="yes";
    CHECK(api.handle(request("/api/settings",encoded(doc)),2).status==400&&settings.missing_reporting);
    doc["missing_reporting"]=false;CHECK(api.handle(request("/api/settings",encoded(doc)),3).status==200&&!settings.missing_reporting&&settings.language=="en");
    auto usb=[&](const char* wire){auto reply=api.usb_preferences(wire);CHECK(reply.has_value());JsonDocument result;CHECK(!deserializeJson(result,*reply));return result;};
    CHECK(!api.usb_preferences(R"({"id":1,"op":"info"})"));
    CHECK(usb(R"({"id":2,"op":"preferences"})")["missing_reporting"]==false);
    CHECK(usb(R"({"id":3,"op":"preferences","missing_reporting":true})")["ok"]==true);
    CHECK(store.load(restored)==ReadStatus::ok&&restored.missing_reporting&&restored.password=="test-password");
    CHECK(usb(R"({"id":4,"op":"preferences","ssid":"bad"})")["ok"]==false);
    CHECK(usb(R"({"id":5,"op":"preferences","missing_reporting":"false"})")["ok"]==false);
    CHECK(settings.missing_reporting);
    CHECK(usb(R"({"id":6,"op":"preferences","missing_reporting":false})")["missing_reporting"]==false);
    auto usb_status=usb(R"({"id":8,"op":"setup","path":"/api/status"})");
    CHECK(usb_status["ok"]==true&&usb_status["status"]==200);
    CHECK(usb_status["body"]["usb_setup_protocol"]==1);
    CHECK(usb_status["body"]["request_key"].isUnbound());
    CHECK(usb_status["body"]["password"].isUnbound());
    CHECK(usb_status["body"]["carto_api_key"].isUnbound());
    CHECK(usb(R"({"id":9,"op":"setup","path":"/api/restart","body":{}})")["ok"]==false);
    api.content_action=[](const std::string& body){return SetupResponse{200,body};};
    auto update_status=usb(R"({"id":90,"op":"setup","path":"/api/content-update","body":{"op":"status"}})");
    CHECK(update_status["ok"]==true&&update_status["body"]["op"]=="status");
    CHECK(usb(R"({"id":91,"op":"setup","path":"/api/health","body":{"op":"status"}})")["status"]==200);
    for(const char* wire:{R"({"id":92,"op":"setup","path":"/api/content-update","body":{"op":"install"}})",
                         R"({"id":93,"op":"setup","path":"/api/health","body":{"op":"audit"}})",
                         R"({"id":94,"op":"setup","path":"/api/content-update","body":{"op":"status","extra":true}})"})
        CHECK(usb(wire)["ok"]==false);
    api.content_action={};
    CHECK(usb(R"({"id":10,"op":"setup","path":"/api/status","body":{}})")["ok"]==false);
    CHECK(usb(R"({"id":11,"op":"setup","path":"/api/settings","body":{"language":"invalid"}})")["status"]==400);
    CHECK(settings.language=="en"&&settings.password=="test-password");
    JsonDocument usb_save;usb_save["id"]=12;usb_save["op"]="setup";usb_save["path"]="/api/settings";
    deserializeJson(doc,configuration);doc["language"]="de";doc["missing_reporting"]=true;usb_save["body"].set(doc.as<JsonObject>());
    CHECK(usb(encoded(usb_save).c_str())["status"]==200);
    CHECK(store.load(restored)==ReadStatus::ok&&restored.language=="de"&&restored.password=="test-password");
    api.maintenance_busy=[](){return true;};
    CHECK(usb(encoded(usb_save).c_str())["status"]==409);
    api.maintenance_busy={};
    CHECK(usb(R"({"id":13,"op":"preferences","missing_reporting":false})")["ok"]==true);
    files.fail=true;CHECK(usb(R"({"id":7,"op":"preferences","missing_reporting":true})")["ok"]==false&&!settings.missing_reporting);
    std::string raw;CHECK(encode_settings(restored,raw));JsonDocument legacy;deserializeJson(legacy,raw);legacy.remove("language");
    CHECK(decode_settings(encoded(legacy),restored)&&restored.language=="en"&&restored.missing_reporting);
    legacy["language"]=123;CHECK(!decode_settings(encoded(legacy),restored));
}
void mesh_retry_continuity_cases() {
    Settings saved;saved.ssid="Saved mesh";Network radio;radio.delay_ms=3000;Provisioning flow(radio);
    flow.begin(saved,ReadStatus::ok,0);CHECK(radio.connects==1);
    flow.tick(saved,45000);CHECK(radio.cancels==1&&flow.phase()=="setup");
    flow.tick(saved,47999);CHECK(radio.connects==1);
    flow.tick(saved,48000);flow.tick(saved,48001);CHECK(radio.connects==2);
    radio.online=true;flow.tick(saved,49000);
    for(Millis now=50000;now<=700000;now+=10000){flow.tick(saved,now);CHECK(radio.connects==2&&radio.cancels==1&&flow.phase()=="online");}
    // Background signal improvement must not tear down a working IP link,
    // even across several old five-minute scan/cooldown windows.
    WifiRoaming roaming;
    for(Millis now=0;now<=1200000;now+=15000)CHECK(!roaming.scan_due(now,true,-88,false,true));
    CHECK(!WifiRoaming::better(-88,-20,true,true));
    // Explicitly unprotected callers retain the old scan hysteresis.
    CHECK(!roaming.scan_due(1200001,true,-88,false));
    CHECK(roaming.scan_due(1260001,true,-88,false));
    Network bounded;bounded.delay_ms=0;Provisioning low(bounded);low.begin(saved,ReadStatus::ok,0);
    low.tick(saved,45000);low.tick(saved,45999);CHECK(bounded.connects==1);
    low.tick(saved,46000);low.tick(saved,46001);CHECK(bounded.connects==2);
}
void station_only_recovery_cases() {
    Settings saved;saved.ssid="Saved mesh";
    Network radio;radio.station_only=true;radio.delay_ms=3000;Provisioning flow(radio);
    flow.begin(saved,ReadStatus::ok,0);CHECK(radio.stops==0&&radio.connects==1);
    flow.tick(saved,45000);CHECK(flow.ap_active()&&radio.starts==1);
    flow.tick(saved,48000);radio.order.clear();flow.tick(saved,48001);
    CHECK(radio.order=="SC"&&radio.stops==1&&radio.connects==2&&!flow.ap_active());
    flow.tick(saved,93001);CHECK(flow.ap_active()&&radio.starts==2);
    radio.phone=true;flow.tick(saved,96001);flow.tick(saved,97000);
    CHECK(radio.stops==1&&radio.connects==2&&flow.ap_active());
    // Explicit Save keeps the phone's setup session available.
    flow.queue_connect(98000);flow.tick(saved,98750);
    CHECK(radio.stops==1&&radio.connects==3&&flow.ap_active());
    radio.online=true;flow.tick(saved,99000);flow.tick(saved,100000);
    CHECK(radio.stops==1&&flow.phase()=="online");
    // A scan-triggered recovery must be marked automatic, not an explicit Save.
    Network background;background.station_only=true;Provisioning automatic(background);
    automatic.begin(saved,ReadStatus::ok,0);automatic.tick(saved,45000);
    automatic.queue_connect(46000,false);background.order.clear();automatic.tick(saved,46750);
    CHECK(background.order=="SC"&&!automatic.ap_active());
    Network protected_radio;protected_radio.station_only=true;Provisioning protected_flow(protected_radio);
    protected_flow.begin(saved,ReadStatus::ok,0);protected_flow.tick(saved,45000);
    protected_radio.phone=true;protected_flow.queue_connect(46000,false);protected_flow.tick(saved,46750);
    CHECK(protected_radio.stops==0&&protected_radio.connects==1&&protected_flow.ap_active());
    // Other platforms retain AP+STA retries by default.
    Network legacy;legacy.delay_ms=3000;Provisioning normal(legacy);
    normal.begin(saved,ReadStatus::ok,0);normal.tick(saved,45000);
    normal.tick(saved,48000);normal.tick(saved,48001);
    CHECK(legacy.stops==0&&legacy.connects==2&&normal.ap_active());
    // Immediate failure after suspending the AP must restore setup access.
    Network failing;failing.station_only=true;failing.delay_ms=3000;Provisioning retry(failing);
    retry.begin(saved,ReadStatus::ok,0);retry.tick(saved,45000);retry.tick(saved,48000);
    failing.connect_ok=false;retry.tick(saved,48001);
    CHECK(failing.stops==1&&failing.starts==2&&retry.ap_active());
    CHECK(saved.ssid=="Saved mesh");
}
void phone_provisioning_cases() {
    Settings settings;settings.ssid="Saved WiFi";Network network;Provisioning setup(network);
    setup.begin(settings,ReadStatus::ok,0);
    setup.tick(settings,45000);CHECK(setup.ap_active());
    setup.tick(settings,105000);setup.tick(settings,105001);CHECK(network.connects==2);
    network.phone=true;setup.tick(settings,105002);
    CHECK(network.cancels==2&&setup.phase()=="setup");
    setup.tick(settings,300000);CHECK(network.connects==2);
    // An explicit Save still connects while the phone is associated.
    setup.queue_connect(300000);setup.tick(settings,300749);CHECK(network.connects==2);
    setup.tick(settings,300750);CHECK(network.connects==3);
    setup.tick(settings,301000);CHECK(network.cancels==2);
    network.online=true;setup.tick(settings,302000);setup.tick(settings,362000);
    CHECK(setup.ap_active());network.phone=false;setup.tick(settings,362001);CHECK(!setup.ap_active());
    // No phone: automatic recovery resumes after the quiet period.
    Network other;Provisioning retry(other);retry.begin(settings,ReadStatus::ok,0);
    retry.tick(settings,45000);other.phone=true;retry.tick(settings,50000);
    other.phone=false;retry.tick(settings,109999);CHECK(other.connects==1);
    retry.tick(settings,110000);retry.tick(settings,110001);CHECK(other.connects==2);
}
void delayed_wifi_cases() {
    // Hosted commands can be pending while the unchanged provisioning timer advances.
    Network radio;radio.start_ok=false;Settings settings;
    Provisioning setup(radio);setup.begin(settings,ReadStatus::missing,0);
    CHECK(!setup.ap_active());CHECK(radio.starts==1);
    for(unsigned now=1;now<5000;++now)setup.tick(settings,now);
    CHECK(radio.starts==1);radio.start_ok=true;setup.tick(settings,5000);
    CHECK(setup.ap_active());CHECK(radio.starts==2);
    settings.ssid="Saved network";setup.queue_connect(6000);setup.tick(settings,6750);
    CHECK(radio.connects==1);CHECK(setup.phase()=="connecting");
    setup.tick(settings,51749);CHECK(radio.cancels==0);
    setup.tick(settings,51750);CHECK(radio.cancels==1);
    setup.tick(settings,111750);setup.tick(settings,111751);CHECK(radio.connects==2);
    radio.online=true;setup.tick(settings,111752);CHECK(setup.phase()=="online");
}
void provisioning_cases() {
    {
        Settings saved;saved.ssid="Saved";Network radio;Provisioning flow(radio);
        flow.begin(saved,ReadStatus::ok,0);
        // A long outage must keep retrying, retain setup access, then recover without a restart.
        for(Millis now=1;now<3600000;now+=1000)flow.tick(saved,now);
        CHECK(radio.connects>30&&radio.connects<40&&flow.ap_active());
        radio.online=true;flow.tick(saved,3600000);CHECK(flow.phase()=="online");
        auto count=radio.connects;flow.tick(saved,3660000);
        CHECK(!flow.ap_active()&&radio.connects==count);
    }
    {
        Settings saved;saved.ssid="Saved";Network radio;Provisioning flow(radio);
        flow.begin(saved,ReadStatus::ok,0);CHECK(radio.connects==1);
        radio.scanning=true;CHECK(flow.scan(true,100).state=="scanning");
        CHECK(radio.cancels==1&&flow.phase()=="setup"&&flow.ap_active());
        flow.queue_connect(200);flow.tick(saved,1000);CHECK(radio.connects==1);
        radio.scanning=false;flow.tick(saved,1001);CHECK(radio.connects==2);
        radio.online=true;flow.tick(saved,1002);flow.scan(true,1003);
        CHECK(radio.cancels==1&&flow.phase()=="online");
    }
    Settings s;s.ssid="Saved network";Network n;Provisioning p(n);p.begin(s,ReadStatus::ok,0);
    CHECK(!p.ap_active()&&n.connects==1);n.online=true;p.tick(s,1);CHECK(p.phase()=="online");
    n.online=false;p.tick(s,2);p.tick(s,3);p.tick(s,4);p.tick(s,45004);CHECK(p.ap_active());
    Network failing;failing.start_ok=false;Provisioning ap(failing);Settings empty;ap.begin(empty,ReadStatus::missing,0);
    CHECK(!ap.ap_active()&&ap.phase()=="network_error");ap.tick(empty,4999);CHECK(failing.starts==1);failing.start_ok=true;ap.tick(empty,5000);CHECK(ap.ap_active());
    Network bad;Provisioning corrupt(bad);corrupt.begin(s,ReadStatus::error,0);corrupt.tick(s,50000);CHECK(bad.connects==0&&corrupt.phase()=="storage_error");
}
void parser_cases() {
    const auto wire=std::string("POST /api/settings HTTP/1.1\r\nHost: planeslate.local\r\nContent-Type: application/json\r\nContent-Length: ")+std::to_string(configuration.size())+"\r\n\r\n"+configuration;
    for(std::size_t chunk=1;chunk<wire.size();++chunk) {
        SetupRequestParser parser;
        for(std::size_t offset=0;offset<wire.size();offset+=chunk) CHECK(parser.feed(wire.data()+offset,std::min(chunk,wire.size()-offset)));
        CHECK(parser.complete()&&!parser.failed()&&parser.request().body==configuration);
    }
    for(const std::string& bad:{std::string("POST /api/settings HTTP/1.1\r\nHost: x\r\nContent-Length: 9999\r\n\r\n"),
        std::string("POST / HTTP/1.1\r\nHost: x\r\nContent-Length: 2\r\nContent-Length: 3\r\n\r\n{}"),
        std::string("POST / HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: chunked\r\n\r\n"),
        std::string("GET / HTTP/1.1\r\nHost: x\r\n\r\nGET / HTTP/1.1\r\nHost: x\r\n\r\n"),std::string(4097,'x')}) {
        SetupRequestParser parser;CHECK(!parser.feed(bad.data(),bad.size())&&parser.failed());
    }
    SetupRequestParser truncated;CHECK(truncated.feed(wire.data(),wire.size()-1)&&!truncated.complete());
}
void timezone_cases() {
    CHECK(timezone_for_time("Unknown/Place",1772323200).empty());
    CHECK(timezone_for_time("Europe/Zurich",1772323200)=="CET-1CEST,M3.5.0,M10.5.0/3");
    // Morocco's Ramadan suspension is not representable by its recurring footer.
    CHECK(timezone_for_time("Africa/Casablanca",1772323200)=="<LCL>-0:00:00");
    CHECK(timezone_for_time("Africa/Casablanca",1782864000)=="<LCL>-1:00:00");
    for(const auto& zone:setup_timezones) {
        if(!zone.count)continue;
        for(std::size_t i=1;i<zone.count;++i) {
            CHECK(zone.transitions[i-1].epoch<zone.transitions[i].epoch);
            auto before=timezone_for_time(zone.name,zone.transitions[i].epoch-1);
            auto after=timezone_for_time(zone.name,zone.transitions[i].epoch);
            CHECK(!before.empty()&&!after.empty());
            if(zone.transitions[i-1].seconds_east!=zone.transitions[i].seconds_east)CHECK(before!=after);
        }
    }
}
// Desktop preview uses the same API/controller; only radio and restart are simulated.
void network_identity_cases() {
    Settings settings;std::string normalized;
    CHECK(product_hostname(mini)=="planeslate-mini"&&product_hostname(micro)=="planeslate-micro");
    CHECK(normalize_device_name("Living Room",normalized)&&normalized=="living-room");
    CHECK(normalize_device_name(" Büro Süd! ",normalized)&&normalized=="buero-sued");
    CHECK(normalize_device_name("planeslate-office.local",normalized)&&normalized=="office");
    CHECK(!normalize_device_name("!!!",normalized)&&!normalize_device_name(std::string(37,'a'),normalized));
    const std::string one="112233445566",two="aabbccddeeff";
    CHECK(resolved_hostname(mini,settings,one)=="planeslate-mini");
    CHECK(resolved_hostname(micro,settings,one)=="planeslate-micro");
    CHECK(nfc_hostname(mini,one)!=nfc_hostname(mini,two));
    MemoryFiles files;AtomicStore atomic(files);SettingsStore store(atomic);
    settings.mdns_conflict=true;CHECK(store.save(settings));Settings rebooted;CHECK(store.load(rebooted)==ReadStatus::ok);
    CHECK(resolved_hostname(mini,rebooted,two)=="planeslate-mini-aabbccddeeff");
    CHECK(resolved_hostname(mini,rebooted,two)!=resolved_hostname(mini,Settings{},one));
    settings.device_name="office";settings.mdns_conflict=false;CHECK(store.save(settings));
    CHECK(store.load(rebooted)==ReadStatus::ok&&resolved_hostname(mini,rebooted,one)=="planeslate-office");
    CHECK(nfc_hostname(mini,one)=="planeslate-mini-112233445566");
    Network network;Provisioning setup(network);SetupApi api(store,settings,setup,mini,"test-nonce");setup.begin(settings,ReadStatus::ok,0);
    api.local_hostname="planeslate-office";api.nfc_hostname=nfc_hostname(mini,one);
    CHECK(api.host_allowed("planeslate-office.local:80")&&api.host_allowed("PLANESLATE-MINI-112233445566.LOCAL"));
    CHECK(!api.host_allowed("planeslate-office.local.attacker.example"));
    JsonDocument config;CHECK(!deserializeJson(config,configuration));config["device_name"]="Living Room";
    CHECK(api.handle(request("/api/settings",encoded(config)),0).status==200&&settings.device_name=="living-room");
    config["device_name"]="!!!";CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400);
    config["device_name"]="Office";config["mdns_conflict"]=true;
    CHECK(api.handle(request("/api/settings",encoded(config)),0).status==400);
    network.online=true;setup.tick(settings,1);
    CHECK(api.host_allowed("192.168.1.42")); // IP access does not depend on mDNS readiness.
}
int simulator(const char* root, const Product& product=micro, const char* airports_path=nullptr, const char* cities_path=nullptr) {
    DirectoryFiles files(root);AtomicStore records(files);SettingsStore store(records);Settings settings;
    auto loaded=store.load(settings);Network network;Provisioning provisioning(network);provisioning.begin(settings,loaded,0);
    SetupApi api(store,settings,provisioning,product,"preview-nonce");api.simulation=true;api.storage_status(loaded);
    api.local_hostname=resolved_hostname(product,settings,"001122334455");api.nfc_hostname=nfc_hostname(product,"001122334455");
    std::string airports,cities;
    if(airports_path&&cities_path){
        auto read=[](const char* path){std::ifstream input(path,std::ios::binary);return std::string(std::istreambuf_iterator<char>(input),{});};
        airports=read(airports_path);cities=read(cities_path);
        api.places_action=[&](const std::string& query){
            PlaceSearch search;
            if(!search.begin(query,{{reinterpret_cast<const std::uint8_t*>(airports.data()),airports.size()},{reinterpret_cast<const std::uint8_t*>(cities.data()),cities.size()}}))return SetupResponse{400,"{}"};
            while(!search.step()){}
            return SetupResponse{search.failed()?503:200,search.result()};
        };
    }
    std::string line;
    while(std::getline(std::cin,line)) {
        JsonDocument input; if(deserializeJson(input,line))return 1;
        auto now=input["now"].as<Millis>();provisioning.tick(settings,now);
        if(network.connects&&settings.password!="wrong-password")network.online=true;
        provisioning.tick(settings,now);
        SetupRequest request{input["method"].as<std::string>(),input["path"].as<std::string>(),input["body"].as<std::string>(),{}};
        for(JsonPair item:input["headers"].as<JsonObject>())request.headers[item.key().c_str()]=item.value().as<std::string>();
        auto response=api.handle(request,now);JsonDocument output;output["status"]=response.status;output["body"]=response.body;
        std::cout<<encoded(output)<<std::endl;
    }
    return 0;
}
}
void place_api_cases(){
    MemoryFiles files;AtomicStore atomic(files);SettingsStore store(atomic);Settings settings;Network network;Provisioning provisioning(network);
    SetupApi api(store,settings,provisioning,micro,"test-nonce");unsigned calls=0;
    api.places_action=[&](const std::string& query){++calls;CHECK(query=="zrh");return SetupResponse{202,{}};};
    CHECK(api.handle(request("/api/places",R"({"q":"zrh"})"),0).status==202);
    for(const auto& payload:{R"({"q":"x"})",R"({"q":7})",R"({"q":"zrh","extra":1})",R"({"q":"zrh\n"})"})
        CHECK(api.handle(request("/api/places",payload),0).status==400);
    auto bad=request("/api/places",R"({"q":"zrh"})");bad.headers["x-planeslate-request"]="wrong";
    CHECK(api.handle(bad,0).status==403);bad.headers["x-planeslate-request"]="test-nonce";bad.headers["origin"]="http://external.example";
    CHECK(api.handle(bad,0).status==403);bad.headers["origin"]="http://planeslate.local";bad.headers["host"]="external.example";
    CHECK(api.handle(bad,0).status==403);CHECK(calls==1);
    api.airports_action=api.places_action;
    CHECK(api.handle(request("/api/airports",R"({"q":"zrh"})"),0).status==202);
    CHECK(api.handle(request("/api/airports",R"({"q":"x"})"),0).status==400);
    auto airport=request("/api/airports",R"({"q":"zrh"})");airport.headers["x-planeslate-request"]="wrong";
    CHECK(api.handle(airport,0).status==403&&calls==2);
    unsigned frames=0;api.display_action=[&](){++frames;return SetupResponse{200,{}};};
    unsigned profiles=0;api.livery_profile_action=[&](const std::string&){++profiles;return SetupResponse{200,"{}"};};
    CHECK(api.handle(request("/api/livery-profile",R"({"op":"status"})"),0).status==200&&profiles==1);
    auto profile=request("/api/livery-profile",R"({"op":"compare"})");profile.headers["x-planeslate-request"]="wrong";
    CHECK(api.handle(profile,0).status==403&&profiles==1);
    profile=request("/api/livery-profile",R"({"op":"compare"})");profile.headers["origin"]="http://external.example";
    CHECK(api.handle(profile,0).status==403&&profiles==1);
    CHECK(api.handle({"GET","/api/livery-profile",{},{{"host","planeslate.local"}}},0).status==405);
    CHECK(api.handle(request("/api/display-frame","{}"),0).status==200&&frames==1);
    CHECK(api.handle(request("/api/display-frame",R"({"extra":1})"),0).status==400&&frames==1);
    auto frame=request("/api/display-frame","{}");frame.headers["x-planeslate-request"]="wrong";
    CHECK(api.handle(frame,0).status==403&&frames==1);
    frame=request("/api/display-frame","{}");frame.headers["origin"]="http://external.example";
    CHECK(api.handle(frame,0).status==403&&frames==1);
    frame=request("/api/display-frame","{}");frame.headers["host"]="external.example";
    CHECK(api.handle(frame,0).status==403&&frames==1);
    CHECK(api.handle({"GET","/api/display-frame",{},{{"host","planeslate.local"}}},0).status==405);
    api.maintenance_busy=[](){return true;};
    CHECK(api.handle(request("/api/display-frame","{}"),0).status==409&&frames==1);
}
void place_search_cases(const char* airports_path,const char* cities_path){
    auto read=[](const char* path){std::ifstream input(path,std::ios::binary);return std::string(std::istreambuf_iterator<char>(input),{});};
    auto airports=read(airports_path),cities=read(cities_path);CHECK(!airports.empty()&&!cities.empty());
    const std::vector<PlaceSearch::Asset> assets={{reinterpret_cast<const std::uint8_t*>(airports.data()),airports.size()},{reinterpret_cast<const std::uint8_t*>(cities.data()),cities.size()}};
    PlaceSearch search;CHECK(!search.begin("x",assets));CHECK(!search.begin(std::string(81,'a'),assets));CHECK(!search.begin("\nq",assets));
    const auto start=std::chrono::steady_clock::now();
    for(const std::string query:{"ZRH","LSZH","Zurich Airport","Zürich CH","Heathrow","LHR","EGLL","impossibleplace123","JP","São Paulo","roggwi"}){
        CHECK(search.begin(query,assets));unsigned steps=0;
        while(!search.step(8192)){if(++steps>=5000)CHECK(false);}
        CHECK(steps<5000);
        CHECK(!search.failed());JsonDocument result;CHECK(!deserializeJson(result,search.result()));CHECK(result.is<JsonArray>());CHECK(result.size()<=20);
        if(query=="impossibleplace123")CHECK(result.size()==0);else CHECK(result.size()>0);
        if(query=="ZRH"||query=="LSZH"||query=="Zurich Airport"){
            bool found=false;for(JsonArray row:result.as<JsonArray>())if(row[6]=="LSZH"){found=true;CHECK(row[4]=="Europe/Zurich");}CHECK(found);
        }
        if(query=="JP")CHECK(result.size()==20);
        if(query=="roggwi"){CHECK(result.size()==2);for(JsonArray row:result.as<JsonArray>()){CHECK(row[0]=="Roggwil");CHECK(row[1]=="CH");}}
    }
    CHECK(search.begin("zrh",assets));CHECK(!search.step(1));search.cancel();CHECK(search.failed());
    std::string damaged="not gzip";CHECK(search.begin("zrh",{{reinterpret_cast<const std::uint8_t*>(damaged.data()),damaged.size()}}));CHECK(search.step());CHECK(search.failed());
    CHECK(search.begin("zrh",assets));while(!search.step()){}CHECK(!search.failed());
    const auto streamed_airport=search.airport_position("ZRH");
    CHECK(streamed_airport&&streamed_airport->latitude>47&&streamed_airport->latitude<48);
    CHECK(search.airport_position("LSZH"));CHECK(!search.airport_position("ZZZZ"));
    for(const std::string query:{"ZRH","roggwi","impossibleplace123"}){
        CHECK(search.begin(query,assets));while(!search.step()){}const auto expected=search.result();
        std::size_t offset=0;unsigned reads=0;
        std::vector<PlaceSearch::Asset> streamed={assets[0],{cities.size(),[&](std::uint8_t* out,std::size_t limit){
            const auto n=std::min({limit,std::size_t(997),cities.size()-offset});
            std::copy_n(cities.data()+offset,n,reinterpret_cast<char*>(out));offset+=n;++reads;return static_cast<int>(n);}}};
        CHECK(search.begin(query,streamed));while(!search.step()){}CHECK(!search.failed());CHECK(search.result()==expected);
        if(query=="ZRH")CHECK(reads==0);else CHECK(reads>0);
    }
    CHECK(search.begin("roggwi",{assets[0],{cities.size(),[](std::uint8_t*,std::size_t){return -1;}}}));
    while(!search.step()){}CHECK(search.failed());search.cancel();
    std::cerr<<"Eleven complete local place searches: "<<std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count()<<" ms (native host, not device timing)\n";
}

void place_index_cases(const char* airports_path,const char* cities_path,const char* index_path){
    auto read=[](const char* path){std::ifstream f(path,std::ios::binary);return std::string(std::istreambuf_iterator<char>(f),{});};
    const auto airports=read(airports_path),cities=read(cities_path),packed=read(index_path);
    auto asset=[](const std::string& s){return PlaceSearch::Asset{reinterpret_cast<const std::uint8_t*>(s.data()),s.size()};};
    const std::vector<PlaceSearch::Asset> sources={asset(airports),asset(cities)};
    PlaceIndex index;CHECK(index.prepare(asset(packed),sources,[](std::size_t n){return std::malloc(n);},[](void* p){std::free(p);}));
    PlaceSearch search;search.use_index(&index);CHECK(search.begin("roggwi",sources));CHECK(!search.step());
    observe_index_allocations=true;index_peak_allocation=0;
    unsigned warm_steps=0;while(!index.warm_step(16384))CHECK(++warm_steps<4000);
    observe_index_allocations=false;CHECK(index_peak_allocation<=8192);
    CHECK(index.ready()&&!index.failed()&&index.bytes()<24*1024*1024&&index.count()>235000);
    {const auto airport=index.airport_position("LSZH");CHECK(airport&&airport->latitude>47&&airport->latitude<48);CHECK(index.airport_position("ZRH"));CHECK(!index.airport_position("ZZZZ"));CHECK(!index.airport_position("London"));}
    for(const std::string q:{"roggwi","roggwil ch","ZRH","zrhx","Heathrow","Zürich CH","São Paulo","JP","jp a","impossibleplace123"}){
        CHECK(search.begin(q,sources));unsigned steps=0;while(!search.step())CHECK(++steps<2000);
        CHECK(!search.failed());JsonDocument rows;CHECK(!deserializeJson(rows,search.result()));CHECK(rows.size()<=20);
        if(q=="roggwi"||q=="roggwil ch"){CHECK(rows.size()==2);for(JsonArray r:rows.as<JsonArray>()){CHECK(r[0]=="Roggwil");CHECK(r[1]=="CH");}if(q=="roggwil ch")CHECK(steps==0);}
        else if(q=="ZRH"){CHECK(rows.size()==1);CHECK(rows[0][6]=="LSZH");}
        else if(q=="zrhx"||q=="impossibleplace123"){CHECK(rows.size()==0);CHECK(steps>0);}
        else CHECK(rows.size()>0);
        if(q=="JP")CHECK(rows.size()==20);
        if(q=="jp a")CHECK(steps>0); // Truncated prior result cannot be narrowed.
    }
    search.cancel();CHECK(search.begin("roggwi",sources));while(!search.step()){}const auto cached=search.result();
    CHECK(search.begin("ROGGWI",sources)&&search.step(1)&&search.result()==cached);
    {
        unsigned allocated=0,released=0;PlaceIndex failure;
        CHECK(!failure.prepare(asset(packed),sources,[&](std::size_t n)->void*{if(++allocated==2)return nullptr;return std::malloc(n);},[&](void* p){++released;std::free(p);}));
        CHECK(failure.failed()&&!failure.ready()&&released==1);
        PlaceSearch fallback;fallback.use_index(&failure);CHECK(fallback.begin("ZRH",sources));while(!fallback.step()){}CHECK(!fallback.failed()&&fallback.result().find("LSZH")!=std::string::npos);
    }
    {
        auto broken=packed;broken[broken.size()/2]^=0x80;PlaceIndex invalid;
        CHECK(invalid.prepare(asset(broken),sources,[](std::size_t n){return std::malloc(n);},[](void* p){std::free(p);}));
        unsigned steps=0;while(!invalid.warm_step())CHECK(++steps<4000);CHECK(invalid.failed()&&!invalid.ready()&&invalid.bytes()==0);
    }
}
void saved_map_preview_cases(){
    for(auto product:{micro,mini}){
        MemoryFiles files;AtomicStore atomic(files);SettingsStore store(atomic);Settings settings;Network network;Provisioning provisioning(network);
        settings.stadia_api_key="saved-stadia-secret";settings.carto_api_key="saved-carto-secret";
        SetupApi api(store,settings,provisioning,product,"test-nonce");unsigned starts=0;
        const auto writes=files.writes;
        api.map_preview_start=[&](const std::string& style,const std::string& key,unsigned z,unsigned x,unsigned y){
            ++starts;CHECK(key==(stadia_style(style)?"saved-stadia-secret":"saved-carto-secret"));CHECK(z==10&&x==500&&y==350);
            return SetupResponse{202,"{\"id\":17}"};
        };
        api.map_preview_result=[](unsigned id){CHECK(id==17);return SetupResponse{200,"png-test-bytes",30};};
        for(const char* style:{"stamen-toner-lite","stamen-toner-dark","stamen-terrain","positron"}){
            JsonDocument input;input["op"]="start";input["style"]=style;input["z"]=10;input["x"]=500;input["y"]=350;
            auto response=api.handle(request("/api/map-preview",encoded(input)),1);CHECK(response.status==202&&response.body.find("secret")==std::string::npos);
            auto unauthenticated=request("/api/map-preview",encoded(input));unauthenticated.headers["x-planeslate-request"]="wrong";
            CHECK(api.handle(unauthenticated,2).status==403);
            input["key"]="client-injection";CHECK(api.handle(request("/api/map-preview",encoded(input)),2).status==400);input.remove("key");
            input["z"]=17;CHECK(api.handle(request("/api/map-preview",encoded(input)),2).status==400);input["z"]=10;
            input["x"]=1024;CHECK(api.handle(request("/api/map-preview",encoded(input)),2).status==400);input["x"]=500;
        }
        CHECK(starts==4&&files.writes==writes&&settings.stadia_api_key=="saved-stadia-secret");
        CHECK(api.handle(request("/api/map-preview","{\"op\":\"start\",\"style\":\"osm\",\"z\":10,\"x\":500,\"y\":350}"),2).status==400);
        settings.stadia_api_key.clear();CHECK(api.handle(request("/api/map-preview","{\"op\":\"start\",\"style\":\"stamen-terrain\",\"z\":10,\"x\":500,\"y\":350}"),3).status==409);
        auto response=api.handle(request("/api/map-preview","{\"op\":\"result\",\"id\":17}"),4);
        CHECK(response.status==200&&response.body=="png-test-bytes"&&response.preview_seconds==30);
        CHECK(api.handle(request("/api/map-preview","{\"op\":\"result\",\"id\":0}"),4).status==400);
    }
}
void carto_api_cases() {
    for(auto product:{micro,mini}){
        MemoryFiles files;AtomicStore atomic(files);SettingsStore store(atomic);Settings settings;Network network;Provisioning setup(network);
        SetupApi api(store,settings,setup,product,"test-nonce");setup.begin(settings,ReadStatus::missing,0);
        JsonDocument config;CHECK(!deserializeJson(config,configuration));config["show_aircraft_trails"]=false;config["altitude_trail_colors"]=true;
        CHECK(api.handle(request("/api/settings",encoded(config)),1).status==200);
        CHECK(!settings.show_aircraft_trails&&settings.altitude_trail_colors);
        Settings reboot;CHECK(store.load(reboot)==ReadStatus::ok&&!reboot.show_aircraft_trails&&reboot.altitude_trail_colors);
        auto status=api.handle({"GET","/api/status",{},{{"host","planeslate.local"}}},2);JsonDocument doc;
        CHECK(!deserializeJson(doc,status.body)&&doc["show_aircraft_trails"]==false&&doc["altitude_trail_colors"]==true);
        for(const char* key:{"show_aircraft_trails","altitude_trail_colors"}){config[key]="false";CHECK(api.handle(request("/api/settings",encoded(config)),3).status==400);CHECK(!settings.show_aircraft_trails&&settings.altitude_trail_colors);config[key]=(std::string(key)=="altitude_trail_colors");}
        config["show_aircraft_trails"]=true;CHECK(api.handle(request("/api/settings",encoded(config)),4).status==200&&settings.show_aircraft_trails&&settings.altitude_trail_colors);
    }
    for(auto product:{micro,mini}) {
        MemoryFiles files;AtomicStore atomic(files);SettingsStore store(atomic);Settings settings;Network network;Provisioning setup(network);
        SetupApi api(store,settings,setup,product,"test-nonce");setup.begin(settings,ReadStatus::missing,0);
        JsonDocument config;CHECK(!deserializeJson(config,configuration));config["map_style"]="dark-matter";config["carto_api_key"]="test-only-secret-key";
        CHECK(api.handle(request("/api/settings",encoded(config)),1).status==200);
        CHECK(settings.map_style=="dark-matter"&&settings.carto_api_key=="test-only-secret-key");
        auto status=api.handle({"GET","/api/status",{},{{"host","planeslate.local"}}},2);
        CHECK(status.body.find("test-only-secret-key")==std::string::npos);
        JsonDocument doc;CHECK(!deserializeJson(doc,status.body)&&doc["carto_key_active"]==true&&doc["map_style"]=="dark-matter");
        Settings reboot;CHECK(store.load(reboot)==ReadStatus::ok&&reboot.carto_api_key=="test-only-secret-key");
        config.remove("carto_api_key");config["map_style"]="positron";CHECK(api.handle(request("/api/settings",encoded(config)),3).status==200);
        CHECK(settings.carto_api_key=="test-only-secret-key"&&settings.map_style=="positron");
        CHECK(store.load(reboot)==ReadStatus::ok&&reboot.carto_api_key=="test-only-secret-key");
        config["carto_api_key"]="replacement-test-key";
        CHECK(api.handle(request("/api/settings",encoded(config)),3).status==200);
        CHECK(store.load(reboot)==ReadStatus::ok&&reboot.carto_api_key=="replacement-test-key");
        files.fail=true;config["carto_api_key"]="unsaved-test-key";
        CHECK(api.handle(request("/api/settings",encoded(config)),3).status==503);
        CHECK(settings.carto_api_key=="replacement-test-key");files.fail=false;
        CHECK(store.load(reboot)==ReadStatus::ok&&reboot.carto_api_key=="replacement-test-key");
        api.storage_status(ReadStatus::ok); // Simulate reopening after successfully loading NVS.
        config.remove("carto_api_key");
        config["map_style"]="bad";CHECK(api.handle(request("/api/settings",encoded(config)),4).status==400&&settings.map_style=="positron");
        config["map_style"]="voyager";config["carto_api_key"]="injected&key";CHECK(api.handle(request("/api/settings",encoded(config)),5).status==400);
        config["carto_api_key"]="";CHECK(api.handle(request("/api/settings",encoded(config)),6).status==200&&settings.carto_api_key.empty());
        CHECK(store.load(reboot)==ReadStatus::ok&&reboot.map_style=="voyager"&&reboot.carto_api_key.empty());
        status=api.handle({"GET","/api/status",{},{{"host","planeslate.local"}}},7);
        CHECK(!deserializeJson(doc,status.body)&&doc["map_effective_style"]=="osm");
        for(const char* style:{"stamen-toner-lite","stamen-toner-dark","stamen-terrain"}){
            config["map_style"]=style;config["stadia_api_key"]="stadia-test-secret";
            CHECK(api.handle(request("/api/settings",encoded(config)),8).status==200);
            CHECK(store.load(reboot)==ReadStatus::ok&&reboot.stadia_api_key=="stadia-test-secret"&&reboot.map_style==style);
            status=api.handle({"GET","/api/status",{},{{"host","planeslate.local"}}},9);
            CHECK(status.body.find("stadia-test-secret")==std::string::npos);
            CHECK(!deserializeJson(doc,status.body)&&doc["stadia_key_active"]==true&&doc["map_effective_style"]==style);
        }
        config.remove("stadia_api_key");CHECK(api.handle(request("/api/settings",encoded(config)),10).status==200&&settings.stadia_api_key=="stadia-test-secret");
        config["stadia_api_key"]="bad&injection";CHECK(api.handle(request("/api/settings",encoded(config)),11).status==400);
        config["stadia_api_key"]="";CHECK(api.handle(request("/api/settings",encoded(config)),12).status==200&&settings.stadia_api_key.empty());
        CHECK(settings.carto_api_key.empty());
    }
}

#include "clock_settings_cases.hpp"
#include "display_theme_settings_cases.hpp"
int main(int argc,char** argv) {
    clock_settings_cases();display_theme_settings_cases();
    {
        WifiPeerPolling peer;
        unsigned queries=0;
        for(unsigned now=0;now<100000;++now)if(peer.due(now,false,1))++queries;
        CHECK(queries==0); // Disconnected loops must never call the C6 peer API.
        for(unsigned now=0;now<100000;++now)if(peer.due(now,true,1))++queries;
        CHECK(queries==20); // Health, status and roaming share a 5-second sample.
        CHECK(!peer.due(99999,true,1));
        CHECK(peer.due(99999,true,2)); // A new association invalidates cached data.
        CHECK(!peer.due(100000,false,2));
        CHECK(peer.due(100001,true,2)); // Reconnect is sampled immediately.
        CHECK(peer.due(0,true,2)); // A monotonic-clock reset cannot freeze polling.
        WifiRecoveryScan recovery;
        CHECK(fresh_wifi_candidate(1000,900,true,6,-29));CHECK(!fresh_wifi_candidate(1000,900,true,6,-81));
        CHECK(!fresh_wifi_candidate(1000,900,false,6,-29));CHECK(!fresh_wifi_candidate(61001,1000,true,6,-29));
        CHECK(!fresh_wifi_candidate(1000,2000,true,6,-29));CHECK(!fresh_wifi_candidate(1000,900,true,0,-29));
        WifiRecoveryScan plus_recovery;CHECK(plus_recovery.due(0,false,true,false,1,1));CHECK(!plus_recovery.due(100,false,true,false,1,1));
        CHECK(!recovery.due(0,false,true,false,1));
        CHECK(!recovery.due(0,true,true,false,3));
        CHECK(!recovery.due(0,false,false,false,3));
        CHECK(!recovery.due(0,false,true,true,3));
        CHECK(recovery.due(0,false,true,false,2));
        CHECK(!recovery.due(299999,false,true,false,4));
        CHECK(recovery.due(300000,false,true,false,4));
        WifiRoaming roam;
        CHECK(!roam.scan_due(0,true,-83,false));
        CHECK(!roam.scan_due(59999,true,-83,false));
        CHECK(roam.scan_due(60000,true,-83,false));
        CHECK(!roam.scan_due(120000,true,-83,false));
        CHECK(roam.scan_due(360000,true,-83,false));
        CHECK(WifiRoaming::better(-83,-39,true));
        CHECK(!WifiRoaming::better(-83,-39,false));
        CHECK(!WifiRoaming::better(-74,-39,true));
        CHECK(!WifiRoaming::better(-83,-72,true));
        CHECK(!WifiRoaming::better(-78,-69,true));
        WifiRoaming intermittent;
        CHECK(!intermittent.scan_due(0,true,-83,false));
        CHECK(!intermittent.scan_due(50000,true,-60,false));
        CHECK(!intermittent.scan_due(60000,true,-83,false));
        CHECK(!intermittent.scan_due(100000,true,-83,true));
        CHECK(!intermittent.scan_due(120000,true,-83,false));
        CHECK(!intermittent.scan_due(179999,true,-83,false));
        CHECK(intermittent.scan_due(180000,true,-83,false));
        CHECK(!intermittent.scan_due(240000,false,-83,false));
    }
    if(argc==2&&std::string(argv[1])=="--qr") {std::cout<<setup_qr_svg();return 0;}
    if(argc==3&&std::string(argv[1])=="--simulate")return simulator(argv[2]);
    if(argc==6&&std::string(argv[1])=="--simulate"&&(std::string(argv[3])=="micro_360"||std::string(argv[3])=="mini_800"||std::string(argv[3])=="plus_1280"))return simulator(argv[2],std::string(argv[3])=="plus_1280"?plus:std::string(argv[3])=="mini_800"?mini:micro,argv[4],argv[5]);
    if(argc>=4&&std::string(argv[1])=="--places-assets")place_search_cases(argv[2],argv[3]);
    if(argc==6&&std::string(argv[4])=="--place-index")place_index_cases(argv[2],argv[3],argv[5]);
    airport_category_settings_cases();status_memory_cases();health_cases();carto_api_cases();saved_map_preview_cases();place_api_cases();api_cases();interaction_settings_cases();preference_cases();delayed_wifi_cases();provisioning_cases();station_only_recovery_cases();phone_provisioning_cases();mesh_retry_continuity_cases();parser_cases();timezone_cases();network_identity_cases();std::cout<<checks<<" setup checks passed\n";
}
