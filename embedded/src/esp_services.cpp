#include "esp_mini_diagnostics.hpp"
#include "esp_services.hpp"
#include "esp_diagnostic_client.hpp"
#include "esp_hosted_guard.hpp"
#include "planeslate/rain_radar.hpp"
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <ctime>
#include <algorithm>
#include <limits>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>

namespace planeslate::esp {
namespace {
portMUX_TYPE traffic_network_lock=portMUX_INITIALIZER_UNLOCKED;
TrafficNetworkDiagnostics traffic_network;
class BoundedBody final : public Stream {
public:
    std::string body;
    std::size_t limit;
    bool overflow = false;
    std::uint32_t started,duration;
    explicit BoundedBody(std::size_t maximum,bool tile) : limit(maximum), started(millis()),duration(tile?4000:30000) {}
    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }
    void flush() override {}
    std::size_t write(std::uint8_t byte) override { return write(&byte, 1); }
    std::size_t write(const std::uint8_t* data, std::size_t size) override {
        if (size > limit - body.size() || static_cast<std::uint32_t>(millis() - started) > duration) { overflow = true; return 0; }
        body.append(reinterpret_cast<const char*>(data), size); return size;
    }
};
bool settings_key(const std::string& key) { return key == "settings.a" || key == "settings.b"; }
}
TrafficNetworkDiagnostics traffic_network_diagnostics(){
    portENTER_CRITICAL(&traffic_network_lock);const auto result=traffic_network;portEXIT_CRITICAL(&traffic_network_lock);return result;
}
HttpReply HttpsTransport::get(const std::string& url, std::size_t limit) {
    HttpReply reply;
    // Direct data providers and demand-only tiles; no cloud-rendered frames.
    const std::string prefix = "https://api.adsb.lol/v2/";
    const std::string fi_prefix="https://opendata.adsb.fi/api/";
    const bool fi=url.compare(0,fi_prefix.size(),fi_prefix)==0&&
        (url.compare(fi_prefix.size(),3,"v2/")==0||url.compare(fi_prefix.size(),7,"v3/lat/")==0);
    const std::string route_prefix = "https://api.adsbdb.com/v0/callsign/";
    const bool weather=url.rfind("https://api.open-meteo.com/v1/forecast?",0)==0||url.rfind("https://customer-api.open-meteo.com/v1/forecast?",0)==0;
    const std::string tile_prefix="https://tile.openstreetmap.org/";
    const std::string carto_prefix="https://basemaps.cartocdn.com/rastertiles/";
    const std::string stadia_prefix="https://tiles.stadiamaps.com/tiles/";
    const bool stadia=url.compare(0,stadia_prefix.size(),stadia_prefix)==0;
    const bool carto=url.compare(0,carto_prefix.size(),carto_prefix)==0;
    bool tile=carto||stadia||url.compare(0,tile_prefix.size(),tile_prefix)==0;
    if(tile){
        auto path=url.substr(carto?carto_prefix.size():stadia?stadia_prefix.size():tile_prefix.size());
        if(carto||stadia){
            const auto slash=path.find('/'),query=path.find(stadia?"?api_key=":"?key=");
            const unsigned query_size=stadia?9:5;
            const auto style=path.substr(0,slash);
            if(slash==std::string::npos||query==std::string::npos||(stadia?(style!="stamen_toner_lite"&&style!="stamen_toner_dark"&&style!="stamen_terrain"):(style!="dark_all"&&style!="light_all"&&style!="voyager"))||
               query<=slash||path.substr(query+query_size).empty()||!valid_carto_key(path.substr(query+query_size))){reply.error="Invalid map tile";return reply;}
            path=path.substr(slash+1,query-slash-1);
        }
        unsigned z=99,x=0,y=0;int consumed=0;
        if(sscanf(path.c_str(),"%u/%u/%u.png%n",&z,&x,&y,&consumed)!=3||consumed!=static_cast<int>(path.size())||z>16||x>=(1u<<z)||y>=(1u<<z)){
            reply.error="Invalid map tile";return reply;
        }
    }
    const bool vrs=url.rfind("https://vrs-standing-data.adsb.lol/routes/",0)==0&&url.find("..") == std::string::npos&&url.size()<120&&url.size()>5&&url.substr(url.size()-5)==".json";
    const bool rain_manifest=weather_radar_request_url(url,false);
    const bool rain_tile=weather_radar_request_url(url,true);
    tile=tile||rain_tile;
    if ((!tile && !fi && !weather && !rain_manifest && !vrs && url.compare(0, prefix.size(), prefix) != 0 && url.compare(0, route_prefix.size(), route_prefix) != 0) || limit > (tile?512*1024:rain_manifest||vrs?16384:weather?65536:provider_body_limit)) { reply.error = "Unsupported HTTPS request"; return reply; }
    if (std::time(nullptr) < 1704067200) { reply.error = "Waiting for a valid clock for TLS"; return reply; }
    const bool traffic=fi||url.compare(0,prefix.size(),prefix)==0;
    const auto attempted_at=millis();
    const auto internal_free=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
    const auto internal_largest=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
    int last_tls_error=0;
    const bool enrichment=vrs||rain_manifest||rain_tile||url.compare(0,route_prefix.size(),route_prefix)==0;
    DiagnosticSecureClient client;client.deadline(enrichment?10000:tile?15000:45000);
    client.useBuiltinCACertBundle(); client.setHandshakeTimeout(tile||enrichment?4:10);
    HTTPClient http;
    http.setConnectTimeout(tile||enrichment?4000:10000); http.setTimeout(tile||enrichment?4000:10000); http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    if (!http.begin(client, url.c_str())) { reply.error = "Cannot initialize provider connection"; return reply; }
    const char* headers[] = {"Retry-After","Cache-Control","Age","Expires"}; http.collectHeaders(headers, 4);
    http.addHeader("Accept", tile?"image/png":"application/json"); http.addHeader("Accept-Encoding", "identity");
    http.setUserAgent("PlaneSlate-Embedded/0.8.4 (+https://planeslate.com)");
    const auto headers_started=millis();
    reply.status = http.GET();
    const auto headers_finished=millis();
    if(reply.status>0)hosted_note_station_activity();
    reply.cache_control=http.header("Cache-Control").c_str();
    reply.expires=http.header("Expires").c_str();
    const String age=http.header("Age");
    if(age.length()>10)reply.age_seconds=std::numeric_limits<unsigned>::max();
    else for(unsigned i=0;i<age.length();++i){
        if(age[i]<'0'||age[i]>'9'){reply.age_seconds=std::numeric_limits<unsigned>::max();break;}
        reply.age_seconds=static_cast<unsigned>(std::min<std::uint64_t>(std::numeric_limits<unsigned>::max(),static_cast<std::uint64_t>(reply.age_seconds)*10+static_cast<unsigned>(age[i]-'0')));
    }
    reply.retry_after_seconds=parse_retry_after(http.header("Retry-After").c_str(),static_cast<std::uint64_t>(std::time(nullptr)));
    if (reply.status == 200) {
        mini_diag::mark(mini_diag::Lane::network,mini_diag::Phase::body);
        client.trace.phase=ConnectionPhase::body;
        if (http.getSize() > static_cast<int>(limit)) reply.error = "Provider response exceeds memory limit";
        else {
            BoundedBody body(limit,tile);
            int written = http.writeToStream(&body);
            if (written < 0 || body.overflow || (http.getSize() >= 0 && written != http.getSize())) reply.error = "Incomplete or oversized provider response";
            else reply.body = std::move(body.body);
            client.trace.phase=reply.error.empty()?ConnectionPhase::complete:ConnectionPhase::body;
        }
    } else if (reply.status <= 0) {
        char detail[160]{};int tls_error=client.lastError(detail,sizeof(detail));
        last_tls_error=tls_error;
        reply.error = "Provider connection failed (" + std::to_string(reply.status) + ")";
        Serial.printf("[provider] service=%s http=%d tls=%d detail=%s\n",fi?"adsb_fi":traffic?"adsb_lol":tile?"map":"route",reply.status,tls_error,detail);
    }
    if(traffic){
        auto attempt=client.trace;attempt.fi=fi;attempt.at_ms=attempted_at;attempt.duration_ms=millis()-attempted_at;
        attempt.http=reply.status;attempt.tls=last_tls_error;attempt.internal_free=internal_free;attempt.internal_largest=internal_largest;
        portENTER_CRITICAL(&traffic_network_lock);
        ++traffic_network.attempts;traffic_network.http=reply.status;traffic_network.tls=last_tls_error;traffic_network.fi=fi;
        traffic_network.attempted_at=attempted_at;traffic_network.duration_ms=millis()-attempted_at;
        traffic_network.internal_free=internal_free;traffic_network.internal_largest=internal_largest;
        if(reply.status==200&&reply.error.empty())traffic_network.consecutive_failures=0;
        else{++traffic_network.failures;++traffic_network.consecutive_failures;}
        auto& history=traffic_network.history;
        if(history.count==history.attempts.size()){
            std::move(history.attempts.begin()+1,history.attempts.end(),history.attempts.begin());
        }else ++history.count;
        history.attempts[history.count-1]=attempt;
        portEXIT_CRITICAL(&traffic_network_lock);
    }
    if(client.expired()){reply.error="HTTPS request deadline exceeded";reply.body.clear();}
    if(url.compare(0,route_prefix.size(),route_prefix)==0){
        auto& t=reply.route_timing;t.dns_ms=client.trace.dns_ms;t.connect_ms=client.trace.connect_ms;t.tls_ms=client.trace.tls_ms;
        const auto connection=t.dns_ms+t.connect_ms+t.tls_ms;const auto header_total=std::uint32_t(headers_finished-headers_started);
        t.headers_ms=header_total>connection?header_total-connection:0;t.body_ms=millis()-headers_finished;t.network_ms=millis()-attempted_at;t.http=reply.status;
    }
    http.end(); return reply;
}
HttpReply HttpsTransport::get_receiver(const std::string& url,std::size_t limit){
    if(!valid_receiver_url(url)||limit>provider_body_limit)return {0,{},"Invalid receiver URL or response limit",0};
    const bool secure=url.rfind("https://",0)==0;
    if(secure&&std::time(nullptr)<1704067200)return {0,{},"Waiting for secure network time",0};
    NetworkClient plain;
    DiagnosticSecureClient tls;tls.deadline(8000);
    if(secure){tls.useBuiltinCACertBundle();tls.setHandshakeTimeout(3);}
    NetworkClient& client=secure?static_cast<NetworkClient&>(tls):plain;
    HTTPClient http;http.setConnectTimeout(2000);http.setTimeout(2000);http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    if(!http.begin(client,url.c_str()))return {0,{},"Cannot connect to own ADS-B receiver",0};
    http.addHeader("Accept","application/json");http.addHeader("Accept-Encoding","identity");
    http.setUserAgent("PlaneSlate-Embedded/0.8.4");
    HttpReply reply;reply.status=http.GET();
    if(reply.status>0)hosted_note_station_activity();
    if(reply.status==200){
        if(http.getSize()>static_cast<int>(limit))reply.error="Receiver response exceeds memory limit";
        else{
            BoundedBody body(limit,false);body.duration=5000;
            const int written=http.writeToStream(&body);
            if(written<0||body.overflow||(http.getSize()>=0&&written!=http.getSize()))reply.error="Incomplete receiver response";
            else reply.body=std::move(body.body);
        }
    }else reply.error="Own ADS-B receiver unavailable";
    http.end();return reply;
}
HttpReply post_missing_report(const std::string& body,const std::function<bool()>& current,MissingReportKind kind) {
    if(body.size()>2048 || !current() || std::time(nullptr)<1704067200)return {0,{},"Reporting unavailable",0};
    DiagnosticSecureClient client;client.deadline(20000);client.useBuiltinCACertBundle();client.setHandshakeTimeout(5);
    HTTPClient http;http.setConnectTimeout(5000);http.setTimeout(5000);http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    const char* url=kind==MissingReportKind::aircraft?"https://liveries.planeslate.com/api/v1/aircraft-reports":kind==MissingReportKind::airline?"https://liveries.planeslate.com/api/v1/airline-reports":"https://liveries.planeslate.com/api/v1/livery-reports";
    if(!http.begin(client,url))return {0,{},"Reporting unavailable",0};
    http.addHeader("Content-Type","application/json");http.setUserAgent("PlaneSlate-Livery-Reports/1");
    int status=current()?http.POST(String(body.c_str())):0;
    http.end();
    return {status,{},status==202?"":"Report unavailable",0};
}
bool SettingsFiles::begin() { if (!ready_) ready_ = nvs_open("planeslate2", NVS_READWRITE, &handle_) == ESP_OK; return ready_; }
Blob SettingsFiles::read(const std::string& key, std::size_t limit) {
    if (!ready_ || !settings_key(key)) return {ReadStatus::error, {}};
    std::size_t size = 0;
    auto status = nvs_get_blob(handle_, key.c_str(), nullptr, &size);
    if (status == ESP_ERR_NVS_NOT_FOUND) return {};
    if (status != ESP_OK || !size || size > limit) return {ReadStatus::error, {}};
    std::string data(size, '\0');
    if (nvs_get_blob(handle_, key.c_str(), data.data(), &size) != ESP_OK || size != data.size()) return {ReadStatus::error, {}};
    return {ReadStatus::ok, std::move(data)};
}
bool SettingsFiles::write_sync(const std::string& key, const std::string& data) {
    return ready_ && settings_key(key) && data.size() <= 8320 && nvs_set_blob(handle_, key.c_str(), data.data(), data.size()) == ESP_OK && nvs_commit(handle_) == ESP_OK;
}
bool SettingsFiles::remove(const std::string& key) {
    if (!ready_ || !settings_key(key)) return false;
    auto status = nvs_erase_key(handle_, key.c_str());
    return status == ESP_ERR_NVS_NOT_FOUND || (status == ESP_OK && nvs_commit(handle_) == ESP_OK);
}
bool SettingsFiles::list(std::vector<std::string>& out) {
    if (!ready_) return false;
    out.clear();
    for (const char* key : {"settings.a", "settings.b"}) {
        auto blob = read(key, 8320);
        if (blob.status == ReadStatus::error) return false;
        if (blob.status == ReadStatus::ok) out.emplace_back(key);
    }
    return true;
}
} // namespace planeslate::esp

