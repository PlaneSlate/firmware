#include "esp_usb_sd.hpp"
#include "esp_livery_update.hpp"
#include "esp_firmware_update.hpp"
#include "esp_mini_diagnostics.hpp"
#include "esp_setup.hpp"
#include "esp_hosted_guard.hpp"
#include "hosted_rpc_guard.hpp"
#include "wifi_work_queue.hpp"
#include "local_network_startup.hpp"
#include <NetworkManager.h>
#include "esp_ui.hpp"
#include "esp_services.hpp"
#include "esp_live.hpp"
#include "planeslate/place_search.hpp"
#include "planeslate/place_index.hpp"
#include "planeslate/directory_files.hpp"
#include "planeslate/sd_transfer.hpp"
#include "planeslate/catalog_library.hpp"
#include "planeslate/firmware_identity.hpp"
#include "planeslate/reference_mappings.hpp"
#include <esp_heap_caps.h>
#include <miniz.h>
#include "planeslate/display_frame.hpp"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <mdns.h>
#include "planeslate/network_identity.hpp"
#include "planeslate/wifi_roaming.hpp"
#include <NetworkServer.h>
#include <esp_random.h>
#include <algorithm>
#include <ctime>
#include <freertos/semphr.h>
#include <lwip/sockets.h>
#include <cerrno>
#include <esp_wifi.h>
#include <esp_netif.h>
#include <atomic>
#include <Preferences.h>
#include <esp_system.h>
#include <esp_timer.h>
#if defined(PLANESLATE_PLACE_BENCH) && defined(PLANESLATE_MICRO)
#include "places_benchmark.hpp"
#endif

namespace planeslate::esp {
namespace { bool usb_input_started=false; SemaphoreHandle_t time_mutex=nullptr; }
namespace {
std::uint8_t* display_image=nullptr;
std::size_t display_image_bytes=0;
Millis next_display_chunk=0;
#if defined(PLANESLATE_MINI)
bool sending_today_poster=false;
#endif

bool compress_display_image(){
    const std::size_t capacity=display_image_bytes*3/4;
    auto* output=static_cast<std::uint8_t*>(heap_caps_malloc(capacity,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    auto* compressor=static_cast<tdefl_compressor*>(heap_caps_malloc(sizeof(tdefl_compressor),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    std::size_t input_bytes=display_image_bytes,output_bytes=capacity;
    const bool compressed=output&&compressor&&
        tdefl_init(compressor,nullptr,nullptr,4|TDEFL_GREEDY_PARSING_FLAG|TDEFL_WRITE_ZLIB_HEADER)==TDEFL_STATUS_OKAY&&
        tdefl_compress(compressor,display_image,&input_bytes,output,&output_bytes,TDEFL_FINISH)==TDEFL_STATUS_DONE&&
        input_bytes==display_image_bytes&&output_bytes>0;
    heap_caps_free(compressor);
    if(!compressed){heap_caps_free(output);return false;}
    heap_caps_free(display_image);
    display_image=output;display_image_bytes=output_bytes;
    return true;
}
#define ASSET(name, symbol) extern const std::uint8_t name##_start[] asm("_binary_web_" symbol "_gz_start"); extern const std::uint8_t name##_end[] asm("_binary_web_" symbol "_gz_end")
ASSET(page, "index_html"); ASSET(script, "app_js"); ASSET(place_script, "place_search_js"); ASSET(zone_script, "timezone_lookup_js"); ASSET(style, "style_css"); ASSET(zones, "timezones_json");
ASSET(airports, "airports_json"); ASSET(look_catalog, "look_catalog_json"); ASSET(health_script,"health_ui_js"); ASSET(poster_logo,"planeslate_logo_svg");
#undef ASSET
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
LocalNetworkStartup local_network_startup;
#endif
PlaceSearch place_search;
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
PlaceSearch device_place_search;
std::optional<SetupResponse> device_place_result;
bool device_place_pending=false;
#endif
PlaceIndex place_index;
HealthFacts health_facts;
std::atomic<unsigned> health_reconnects{0},health_disconnects{0},health_last_disconnect{0};
std::atomic<bool> health_seen_ip{false};
std::atomic<std::uint32_t> health_connected_at{0};
Millis next_health_sample=0,next_update_sample=0;
unsigned update_state(const std::string& body){
    JsonDocument doc;if(deserializeJson(doc,body))return 0;const auto state=doc["state"].as<std::string>();
    if(state=="error"||state=="failed")return 4;if(state=="current"||state=="installed")return 3;
    if(state=="idle"||state=="available")return 1;
    if(state=="queued"||state=="checking"||state=="downloading"||state=="installing"||state=="verifying"||state=="rebooting")return 2;
    return 0;
}
ResetReason reset_reason(){switch(esp_reset_reason()){
    case ESP_RST_POWERON:return ResetReason::power_on;case ESP_RST_SW:return ResetReason::software;
    case ESP_RST_PANIC:return ResetReason::panic;case ESP_RST_INT_WDT:case ESP_RST_TASK_WDT:case ESP_RST_WDT:return ResetReason::watchdog;
    case ESP_RST_BROWNOUT:return ResetReason::brownout;case ESP_RST_DEEPSLEEP:return ResetReason::deep_sleep;
    case ESP_RST_UNKNOWN:return ResetReason::unknown;default:return ResetReason::other;}}
SetupResponse begin_places(const std::string& query,bool airports_only,PlaceSearch& search=place_search){
    std::vector<PlaceSearch::Asset> assets{{airports_start,static_cast<std::size_t>(airports_end-airports_start)}};
    if(!airports_only){
        DirectoryFiles files("/sdcard");const auto raw=installed_manifest(files,"catalog");JsonDocument manifest;
        if(raw.status==ReadStatus::ok&&validate_catalog_manifest(files,raw.data,false)&&!deserializeJson(manifest,raw.data)&&!manifest["places"].isUnbound()){
            const auto meta=manifest["places"];auto reader=files.open(meta["path"].as<std::string>());
            if(reader){std::shared_ptr<Reader> input(std::move(reader));assets.emplace_back(meta["bytes"].as<unsigned>(),
                [input](std::uint8_t* data,std::size_t size){return input->read(reinterpret_cast<char*>(data),size);});}
        }
    }
    if(!search.begin(query,assets))return {400,"{\"error\":\"Invalid place query\"}"};
    return {202,{}};
}
bool place_pending=false;
DNSServer dns;
// Diagnostic aliases distinguish mesh radios without logging their MAC or SSID.
// Random boot salt makes these identifiers local to one diagnostic session.
std::uint32_t diagnostic_salt=0;
unsigned long radio_alias(const std::uint8_t* bssid){
    std::uint32_t value=2166136261u^diagnostic_salt;
    for(unsigned i=0;i<6;++i)value=(value^bssid[i])*16777619u;
    return static_cast<unsigned long>(value);
}
class WifiSetup final : public SetupNetwork {
public:
    std::string diagnostic_ssid;
    std::atomic<bool> ap{false};
    std::atomic<unsigned> attempts{0};
#if defined(PLANESLATE_MINI)
    WifiRadioRestart radio_restart;
#endif
    std::atomic<unsigned> ap_clients{0}, ap_leases{0};
    unsigned long ap_checked=0;
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_MICRO) || defined(PLANESLATE_PLUS)
    WifiMeshCandidates mesh;
    portMUX_TYPE mesh_lock=portMUX_INITIALIZER_UNLOCKED;
    std::size_t mesh_password_id=0;
    bool mesh_credentials_seen=false;
    static WifiMeshCandidates::Radio mesh_radio(const std::uint8_t* bytes){WifiMeshCandidates::Radio r{};std::copy(bytes,bytes+6,r.begin());return r;}
    void mesh_begin(std::uint32_t now){portENTER_CRITICAL(&mesh_lock);mesh.begin_scan(now);portEXIT_CRITICAL(&mesh_lock);}
    void mesh_add(const wifi_ap_record_t& ap){const auto r=mesh_radio(ap.bssid);portENTER_CRITICAL(&mesh_lock);mesh.add(r,ap.primary,ap.rssi);portEXIT_CRITICAL(&mesh_lock);}
    std::optional<WifiMeshCandidates::Candidate> mesh_best(std::uint32_t now){portENTER_CRITICAL(&mesh_lock);auto r=mesh.best(now);portEXIT_CRITICAL(&mesh_lock);return r;}
    void mesh_failed(const std::uint8_t* bssid,unsigned reason){const auto r=mesh_radio(bssid);portENTER_CRITICAL(&mesh_lock);const bool noted=mesh.failed(r,reason,millis());portEXIT_CRITICAL(&mesh_lock);if(noted)Serial.printf("[wifi-mesh] cooldown_radio=%08lx reason=%u seconds=300\n",radio_alias(bssid),reason);}
    void mesh_associated(const std::uint8_t* bssid){const auto r=mesh_radio(bssid);portENTER_CRITICAL(&mesh_lock);mesh.associated(r);portEXIT_CRITICAL(&mesh_lock);}
    void mesh_got_ip(){portENTER_CRITICAL(&mesh_lock);mesh.got_ip();portEXIT_CRITICAL(&mesh_lock);}
    void mesh_attempt(const std::optional<WifiMeshCandidates::Candidate>& candidate){portENTER_CRITICAL(&mesh_lock);mesh.begin_attempt(candidate,millis());portEXIT_CRITICAL(&mesh_lock);}
    void mesh_timeout(){portENTER_CRITICAL(&mesh_lock);const auto radio=mesh.attempt_timeout(millis());portEXIT_CRITICAL(&mesh_lock);if(radio)Serial.printf("[wifi-mesh] attempt_timeout_radio=%08lx seconds=300\n",radio_alias(radio->data()));}
    void mesh_credentials(const Settings& settings){
        const auto id=std::hash<std::string>{}(settings.password);
        if(!mesh_credentials_seen||settings.ssid!=diagnostic_ssid||id!=mesh_password_id){portENTER_CRITICAL(&mesh_lock);mesh.reset();portEXIT_CRITICAL(&mesh_lock);mesh_credentials_seen=true;mesh_password_id=id;}
    }
#endif
    WifiRoaming roaming;
    WifiPeerPolling peer_poll;
    WifiRecoveryScan recovery_scan;

    bool roaming_scan=false, recovering_radio=false, preferred_radio=false;
    std::array<std::uint8_t,6> best_radio{};
    int best_rssi=-127;
    unsigned best_channel=0;
    Millis best_sampled_at=0;
    std::string best_ssid;
    std::atomic<unsigned> roaming_switches{0};
    bool setup_client_active() const override { return ap_clients.load()!=0; }
    portMUX_TYPE peer_lock=portMUX_INITIALIZER_UNLOCKED;
    wifi_ap_record_t peer_result{};
    bool peer_valid=false;
    std::atomic<bool> peer_failed{false};
    std::atomic<bool> peer_task_started{false};
    std::atomic<bool> peer_paused{false};
    static void peer_worker(void* context){
        auto& self=*static_cast<WifiSetup*>(context);
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
        HostedPeerLoss peer_loss;
#else
        unsigned errors=0;
#endif
        for(;;){
            // Large TLS transfers own the C6 transport during maintenance.
            // An optional RSSI query must not trigger a station disconnect when
            // its control response is delayed by that transfer.
            if(self.peer_paused.load()){
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
                peer_loss.confirmed(0,false,true);
#else
                errors=0;
#endif
                vTaskDelay(pdMS_TO_TICKS(1000));continue;
            }
            auto connection=health_connected_at.load();
            const bool online=connection!=0&&WiFi.status()==WL_CONNECTED;
            wifi_ap_record_t result{};
            mini_diag::mark(mini_diag::Lane::peer,mini_diag::Phase::peer_query);
            const auto status=online?esp_wifi_sta_get_ap_info(&result):ESP_ERR_WIFI_NOT_CONNECT;
            mini_diag::mark(mini_diag::Lane::peer,mini_diag::Phase::idle);
            portENTER_CRITICAL(&self.peer_lock);
            const bool same_connection=online&&health_connected_at.load()==connection;
            self.peer_valid=same_connection&&status==ESP_OK;
            if(self.peer_valid)self.peer_result=result;
            portEXIT_CRITICAL(&self.peer_lock);
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
            if(peer_loss.confirmed(connection,same_connection&&status==ESP_ERR_WIFI_NOT_CONNECT,
                                   self.peer_paused.load()||hosted_station_active())){
                // Let normal provisioning reconnect. An old sample must not
                // clear the IP event from a newer association.
                health_connected_at.compare_exchange_strong(connection,0);
            }
#else
            if(online&&status!=ESP_OK&&!self.peer_paused.load()){
                // A stale Arduino connected flag must not suppress reconnects.
                if(++errors>=3){self.peer_failed.store(true);health_connected_at.store(0);esp_wifi_disconnect();errors=0;}
            }else{errors=0;if(status==ESP_OK)self.peer_failed.store(false);}
#endif
            vTaskDelay(pdMS_TO_TICKS(status==ESP_OK?5000:15000));
        }
    }
    std::optional<wifi_ap_record_t> peer(Millis){
        if(!peer_task_started.exchange(true)){
            peer_task_started=xTaskCreate(peer_worker,"planeslate-peer",4096,this,1,nullptr)==pdPASS;
        }
        wifi_ap_record_t result{};bool valid;
        portENTER_CRITICAL(&peer_lock);valid=peer_valid;result=peer_result;portEXIT_CRITICAL(&peer_lock);
        if(valid&&connected())return result;
        return std::nullopt;
    }
    void station_diagnostic_direct(){
        wifi_ap_record_t peer{};const auto cached=this->peer(millis());auto result=cached?ESP_OK:ESP_ERR_WIFI_NOT_CONNECT;if(cached)peer=*cached;
        if(result==ESP_OK)Serial.printf("[wifi-peer] radio=%08lx channel=%u rssi=%d auth=%u\n",radio_alias(peer.bssid),peer.primary,peer.rssi,static_cast<unsigned>(peer.authmode));
        else Serial.printf("[wifi-peer] unavailable=%s\n",esp_err_to_name(result));
        // AP capabilities are not proof of the negotiated station PHY. Record
        // both separately for controlled b/g/n versus Wi-Fi 6 comparisons.
        if(result==ESP_OK)Serial.printf("[wifi-peer-phy] ap_b=%u ap_g=%u ap_n=%u ap_ax=%u\n",unsigned(peer.phy_11b),unsigned(peer.phy_11g),unsigned(peer.phy_11n),unsigned(peer.phy_11ax));
        std::uint8_t protocols=0;result=esp_wifi_get_protocol(WIFI_IF_STA,&protocols);
        Serial.printf("[wifi-protocol] allowed=%u result=%d\n",unsigned(protocols),int(result));
        wifi_config_t config{};result=esp_wifi_get_config(WIFI_IF_STA,&config);
        if(result==ESP_OK)Serial.printf("[wifi-policy] scan=%u sort=%u fixed_radio=%u channel=%u\n",static_cast<unsigned>(config.sta.scan_method),static_cast<unsigned>(config.sta.sort_method),config.sta.bssid_set,config.sta.channel);
    }
    void ap_health(bool diagnose=false) {
        if(!ap)return;
        auto* netif=WiFi.AP.netif();
        esp_netif_dhcp_status_t state=ESP_NETIF_DHCP_INIT;
        auto status=netif?esp_netif_dhcps_get_status(netif,&state):ESP_ERR_INVALID_STATE;
        const bool up=netif&&esp_netif_is_netif_up(netif);
        if(status==ESP_OK&&up&&state!=ESP_NETIF_DHCP_STARTED){
            auto result=esp_netif_dhcps_start(netif);
            Serial.printf("[wifi-ap] DHCP restart=%s\n",esp_err_to_name(result));
            esp_netif_dhcps_get_status(netif,&state);
        }
        if(diagnose)Serial.printf("[wifi-ap] up=%d dhcp=%d status=%s clients_mask=%u leases=%u\n",up,static_cast<int>(state),esp_err_to_name(status),ap_clients.load(),ap_leases.load());
    }
    WifiScan scan_result;
    unsigned long last_scan=0;
    bool scanned=false, scan_event_installed=false;
    std::atomic<int> scan_done{-1};
    std::atomic<unsigned> scan_found{0};
    void scan_failed(const char* stage,esp_err_t error){
        scan_result.state="failed";scan_result.networks.clear();
        scan_result.message=std::string("Wi-Fi search failed: ")+stage+" ("+esp_err_to_name(error)+"). Please retry.";
        Serial.printf("[wifi-scan] %s failed: %s (%d)\n",stage,esp_err_to_name(error),static_cast<int>(error));
    }
    WifiScan scan_direct(bool start) {
        if(scan_result.state=="scanning"){
            int status=scan_done.exchange(-1);
            if(status<0&&millis()-last_scan<30000)return scan_result;
            if(status<0){esp_wifi_scan_stop();scan_failed("timeout",ESP_ERR_TIMEOUT);return scan_result;}
            if(status!=0){scan_failed("radio scan",ESP_FAIL);return scan_result;}
            // Read Hosted RPC results on the main task, never inside the Wi-Fi event callback.
            uint16_t count=0;auto error=esp_wifi_scan_get_ap_num(&count);
            Serial.printf("[wifi-scan] radio complete, event count=%u, RPC count=%u, result=%s\n",scan_found.load(),count,esp_err_to_name(error));
            if(error!=ESP_OK){scan_failed("network count",error);return scan_result;}
            std::unique_ptr<wifi_ap_record_t[]> records(new(std::nothrow) wifi_ap_record_t[32]{});
            if(!records){esp_wifi_clear_ap_list();scan_failed("result memory",ESP_ERR_NO_MEM);return scan_result;}
            uint16_t amount=std::min<uint16_t>(count,32);
            if(amount){error=esp_wifi_scan_get_ap_records(&amount,records.get());
                if(error!=ESP_OK){scan_failed("network list",error);return scan_result;}}
            else esp_wifi_clear_ap_list();
            scan_result.networks.clear();
            best_rssi=-127;best_channel=0;
            best_ssid=diagnostic_ssid;best_sampled_at=millis();
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_MICRO) || defined(PLANESLATE_PLUS)
            mesh_begin(millis());
#endif
            unsigned matches=0;
            for(unsigned i=0;i<amount;++i){auto& item=records[i];
                std::string ssid(reinterpret_cast<char*>(item.ssid),strnlen(reinterpret_cast<char*>(item.ssid),32));
                if(!diagnostic_ssid.empty()&&ssid==diagnostic_ssid){
                    ++matches;
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_MICRO) || defined(PLANESLATE_PLUS)
                    mesh_add(item);
#else
                    if(item.rssi>best_rssi){best_rssi=item.rssi;best_channel=item.primary;std::copy(item.bssid,item.bssid+6,best_radio.begin());}
#endif
                    Serial.printf("[wifi-candidate] radio=%08lx channel=%u rssi=%d auth=%u\n",radio_alias(item.bssid),item.primary,item.rssi,static_cast<unsigned>(item.authmode));
                }
                scan_result.networks.push_back({ssid,item.rssi,item.authmode!=WIFI_AUTH_OPEN});
            }
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_MICRO) || defined(PLANESLATE_PLUS)
            if(const auto candidate=mesh_best(millis())){best_radio=candidate->radio;best_channel=candidate->channel;best_rssi=candidate->rssi;}
#endif
            Serial.printf("[wifi-candidates] saved_network_matches=%u records=%u total=%u\n",matches,amount,count);
            scan_result=normalized_scan(std::move(scan_result));scan_result.state="complete";scan_result.message.clear();
            Serial.printf("[wifi-scan] finished: %u visible networks\n",static_cast<unsigned>(scan_result.networks.size()));
        }
        if(start&&(!scanned||millis()-last_scan>=15000)){
            if(!scan_event_installed){WiFi.onEvent([this](WiFiEvent_t,WiFiEventInfo_t info){scan_found.store(info.wifi_scan_done.number);scan_done.store(static_cast<int>(info.wifi_scan_done.status));},ARDUINO_EVENT_WIFI_SCAN_DONE);scan_event_installed=true;}
            scanned=true;last_scan=millis();scan_result.networks.clear();scan_result.message.clear();scan_done.store(-1);
            if(!WiFi.enableSTA(true)){scan_failed("station mode",ESP_FAIL);return scan_result;}
            wifi_scan_config_t config{};config.show_hidden=true;config.scan_type=WIFI_SCAN_TYPE_ACTIVE;
            config.scan_time.active.min=100;config.scan_time.active.max=300;
            scan_result.state="scanning";
            auto error=esp_wifi_scan_start(&config,false);
            Serial.printf("[wifi-scan] start: %s, mode=%d, station=%d\n",esp_err_to_name(error),static_cast<int>(ap?WIFI_AP_STA:WIFI_STA),static_cast<int>(WiFi.status()));
            if(error!=ESP_OK)scan_failed("start",error);
        }
        return scan_result;
    }
    bool start_ap_direct() {
        if (!WiFi.mode(WIFI_AP_STA)) return false;
        if (!WiFi.softAP(setup_ssid) || !WiFi.softAPConfig(IPAddress(192,168,4,1), IPAddress(192,168,4,1), IPAddress(255,255,255,0))) return false;
        #if defined(PLANESLATE_MICRO)
        dns.start(53, "*", IPAddress(192,168,4,1));
#endif
        ap = true; ap_health(true); return true;
    }
    void stop_ap_direct() {
#if defined(PLANESLATE_MINI)
        if(ap.load()&&attempts.load()>=3)Serial.println("[wifi-recovery] suspending unused setup AP for station-only retry");
#endif
#if defined(PLANESLATE_MICRO)
        dns.stop();
#endif
 WiFi.softAPdisconnect(false); WiFi.mode(WIFI_STA); ap = false; }
    bool connect_direct(const Settings& settings) {
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_MICRO) || defined(PLANESLATE_PLUS)
        mesh_credentials(settings);
#endif
        if(settings.ssid!=diagnostic_ssid)preferred_radio=false;
        diagnostic_ssid=settings.ssid;peer_failed.store(false);
        if (!WiFi.mode(ap ? WIFI_AP_STA : WIFI_STA)) return false;
        // A mode toggle alone leaves the driver running when the setup AP is
        // up. After repeated failures, restart the radio too, without rebooting
        // the device or interrupting a phone that is configuring it.
        if (attempts.load() >= 3) {
#if defined(PLANESLATE_MINI)
            if(radio_restart.due(millis(),connected(),setup_client_active(),attempts.load())){
                const auto stopped=esp_wifi_stop();
                const auto started=stopped==ESP_OK?esp_wifi_start():stopped;
                Serial.printf("[wifi-recovery] full_radio_restart stop=%s start=%s\n",esp_err_to_name(stopped),esp_err_to_name(started));
                if(stopped!=ESP_OK||started!=ESP_OK)return false;
                WiFi.setSleep(false);
            }else
#endif
            {
                Serial.println("[wifi-recovery] restarting station after repeated failures");
                if (!WiFi.enableSTA(false) || !WiFi.enableSTA(true)) return false;
            }
            attempts.store(0);
        }
        ++attempts;
        WiFi.disconnect(false, false);
#if (defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)) && defined(PLANESLATE_DIAGNOSTIC_WIFI_BGN)
        // Local A/B diagnostic only; production builds keep the SDK default.
        const auto protocol_result=esp_wifi_set_protocol(WIFI_IF_STA,WIFI_PROTOCOL_11B|WIFI_PROTOCOL_11G|WIFI_PROTOCOL_11N);
        Serial.printf("[wifi-protocol-test] bgn_only=1 result=%d\n",int(protocol_result));
        if(protocol_result!=ESP_OK)return false;
#endif
        WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
        WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);
        // Pin only this attempt to the verified stronger mesh radio. A failed
        // attempt falls back to the usual all-channel selection on the next retry.
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_MICRO) || defined(PLANESLATE_PLUS)
        const auto candidate=best_ssid==settings.ssid?mesh_best(millis()):std::nullopt;
        const bool pin=candidate.has_value();
        if(candidate){best_radio=candidate->radio;best_channel=candidate->channel;best_rssi=candidate->rssi;}
#else
        const bool fresh_strong=fresh_wifi_candidate(millis(),best_sampled_at,best_ssid==settings.ssid,best_channel,best_rssi);
        const bool pin=preferred_radio||fresh_strong;
#endif
        Serial.printf("[wifi-connect-radio] pinned=%u radio=%08lx channel=%u candidate_rssi=%d\n",pin,pin?radio_alias(best_radio.data()):0ul,pin?best_channel:0,pin?best_rssi:0);
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_MICRO) || defined(PLANESLATE_PLUS)
        mesh_attempt(candidate);
#endif
        const bool started = WiFi.STA.connect(settings.ssid.c_str(), settings.password.c_str(),
            pin?best_channel:0,pin?best_radio.data():nullptr);
        preferred_radio=false;
        Serial.printf("[wifi-connect] attempt=%u started=%d\n", attempts.load(), started);
        return started;
    }
    void cancel_connect_direct() {
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_MICRO) || defined(PLANESLATE_PLUS)
        if(!health_connected_at.load())mesh_timeout();
#endif
        WiFi.disconnect(false, false);
    }
    bool station_only_recovery() const override {
#if defined(PLANESLATE_MINI)
        return attempts.load()>=3;
#else
        return false;
#endif
    }
    Millis retry_delay() override {
        // This reads bounded local state only; never issue a Hosted RPC here.
        // A queued cancellation marks the failed AP on the radio owner before
        // the next connection starts three seconds later.
        return mesh_best(millis()) ? 3000 : 60000;
    }
    bool connected() const override { return !peer_failed.load()&&health_connected_at.load()!=0&&WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0,0,0,0); }
    bool maintain_roaming_direct(Millis now,bool paused,bool recovery_idle){
        if(roaming_scan){
            auto result=scan(false);
            if(result.state=="scanning")return false;
            roaming_scan=false;const bool recovering=recovering_radio;recovering_radio=false;
            const bool protected_radio=paused||setup_client_active();
            const auto current=!protected_radio?peer(now):std::nullopt;
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_MICRO) || defined(PLANESLATE_PLUS)
            const bool recovery_candidate=mesh_best(millis()).has_value();
#else
            const bool recovery_candidate=best_rssi>=-75;
#endif
            if(recovering&&!protected_radio&&!connected()&&result.state=="complete"&&recovery_candidate){
                preferred_radio=true;
                Serial.printf("[wifi-recovery] strongest saved-network radio=%08lx channel=%u rssi=%d\n",radio_alias(best_radio.data()),best_channel,best_rssi);
                return true;
            }
            if(current&&result.state=="complete"&&WifiRoaming::better(current->rssi,best_rssi,
                    !std::equal(best_radio.begin(),best_radio.end(),current->bssid),true)){
                preferred_radio=true;++roaming_switches;
                Serial.printf("[wifi-roam] stronger radio: current=%d candidate=%d channel=%u\n",current->rssi,best_rssi,best_channel);
                return true;
            }
            return false;
        }
        const bool blocked=paused||setup_client_active()||scan_result.state=="scanning";
#if defined(PLANESLATE_PLUS) || defined(PLANESLATE_MINI) || defined(PLANESLATE_MICRO)
        constexpr unsigned recovery_attempts=1;
#else
        constexpr unsigned recovery_attempts=2;
#endif
        if(recovery_scan.due(now,connected(),recovery_idle,blocked,attempts.load(),recovery_attempts)){
            roaming_scan=scan(true).state=="scanning";recovering_radio=roaming_scan;
            if(roaming_scan)Serial.println("[wifi-recovery] searching saved-network radios between connection attempts");
            return false;
        }
        const auto current=!blocked?peer(now):std::nullopt;
        if(roaming.scan_due(now,current.has_value(),current?current->rssi:0,blocked,true)){
            roaming_scan=scan(true).state=="scanning";
        }
        return false;
    }

#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
    enum Work : unsigned { ap_start,ap_stop,station_connect,station_cancel,search,maintenance,diagnose,work_count };
    struct Command { Work kind; std::unique_ptr<Settings> settings; bool paused=false,recovery=false; };
    WifiWorkQueue<Command,work_count> work;
    TaskHandle_t radio_task=nullptr;
    SemaphoreHandle_t scan_mutex=nullptr;
    WifiScan published_scan,ui_scan;
    std::atomic<bool> reconnect_requested{false};
    Millis next_maintenance=0;
    WifiRetryWindow<work_count> retry_window;
    bool in_radio() const {return radio_task&&xTaskGetCurrentTaskHandle()==radio_task;}
    bool submit(Work kind,const Settings* settings=nullptr,bool paused=false,bool recovery=false){
        if(!local_network_startup.ready())return false;
        if(!radio_task){
            if(!scan_mutex)scan_mutex=xSemaphoreCreateMutex();
            if(!scan_mutex||xTaskCreate(radio_worker,"mini-wifi",8192,this,1,&radio_task)!=pdPASS)return false;
        }
        if(work.pending(kind))return false;
        auto command=std::unique_ptr<Command>(new(std::nothrow) Command{kind,{},paused,recovery});
        if(!command)return false;
        if(settings){command->settings.reset(new(std::nothrow) Settings(*settings));if(!command->settings)return false;}
        return work.push(kind,std::move(command));
    }
    static void radio_worker(void* context){
        auto& self=*static_cast<WifiSetup*>(context);
        for(;;){
            auto command=self.work.pop();
            if(command){
                const auto kind=command->kind;const auto now=static_cast<std::uint32_t>(millis());
                if(self.retry_window.ready(kind,now)){
                    bool ok=true;
                    switch(kind){
                    case ap_start:ok=self.start_ap_direct();break;
                    case ap_stop:self.stop_ap_direct();break;
                    case station_connect:ok=self.connect_direct(*command->settings);break;
                    case station_cancel:self.cancel_connect_direct();break;
                    case search:self.scan_direct(true);break;
                    case maintenance:if(self.maintain_roaming_direct(millis(),command->paused,command->recovery))self.reconnect_requested=true;break;
                    case diagnose:self.station_diagnostic_direct();break;
                    default:break;
                    }
                    // Failed hosted calls must not cause a retry storm.
                    if(kind==ap_start||kind==station_connect)self.retry_window.complete(kind,ok,millis());
                }
            }
            if(self.scan_result.state=="scanning")self.scan_direct(false);
            if(xSemaphoreTake(self.scan_mutex,portMAX_DELAY)==pdTRUE){self.published_scan=self.scan_result;xSemaphoreGive(self.scan_mutex);}
            if(command)self.work.finish(command->kind);
            vTaskDelay(pdMS_TO_TICKS(50));
        }
    }
#endif
    WifiScan scan(bool start) override {
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
        if(in_radio())return scan_direct(start);
        if(start&&!work.pending(search)&&submit(search)){ui_scan.state="scanning";ui_scan.networks.clear();ui_scan.message.clear();}
        if(!work.pending(search)&&scan_mutex&&xSemaphoreTake(scan_mutex,0)==pdTRUE){ui_scan=published_scan;xSemaphoreGive(scan_mutex);}
        return ui_scan;
#else
        return scan_direct(start);
#endif
    }
    bool start_ap() override {
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
        if(in_radio())return start_ap_direct();
        // A queued stop must finish before a new start can be reported ready.
        if(ap.load()&&!work.pending(ap_stop))return true;submit(ap_start);return false;
#else
        return start_ap_direct();
#endif
    }
    void stop_ap() override {
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
        if(!in_radio()){submit(ap_stop);return;}
#endif
        stop_ap_direct();
    }
    bool connect(const Settings& settings) override {
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
        if(!in_radio())return submit(station_connect,&settings);
#endif
        return connect_direct(settings);
    }
    void cancel_connect() override {
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
        if(!in_radio()){submit(station_cancel);return;}
#endif
        cancel_connect_direct();
    }
    bool maintain_roaming(Millis now,bool paused,bool recovery){
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
        if(!in_radio()){
            if(now>=next_maintenance){next_maintenance=now+1000;submit(maintenance,nullptr,paused,recovery);}
            return reconnect_requested.exchange(false);
        }
#endif
        return maintain_roaming_direct(now,paused,recovery);
    }
    void station_diagnostic(){
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
        if(!in_radio()){submit(diagnose);return;}
#endif
        station_diagnostic_direct();
    }

    std::string address() const override { return connected() ? std::string(WiFi.localIP().toString().c_str()) : std::string{}; }
} network;
Provisioning provisioning(network);
std::unique_ptr<SetupApi> api;
Settings* saved_settings = nullptr;
SettingsStore* identity_store = nullptr;
Product identity_product = mini;
std::string hardware_id, published_hostname, published_addresses;
Millis mdns_started = 0, mdns_check = 0;
NetworkServer server(80);
NetworkClient client;
SetupRequestParser parser;
Millis started = 0, last_io = 0, mdns_retry = 0;
bool serving = false, mdns = false, mdns_service_ready = false;
bool time_started = false;
std::string response_header, dynamic_body;
std::size_t header_offset = 0, body_offset = 0, body_size = 0;
const std::uint8_t* body_data = nullptr;
PlacesCatalog places_body;
bool places_download_waiting=false;

void tick_identity(Millis now) {
    if(now<mdns_check)return;
    mdns_check=now+1000;
    const auto desired=resolved_hostname(identity_product,*saved_settings,hardware_id);
    const auto canonical=nfc_hostname(identity_product,hardware_id);
    const auto lan=network.connected()?WiFi.localIP():IPAddress(0,0,0,0);
    const auto ap=network.ap?WiFi.softAPIP():IPAddress(0,0,0,0);
    const std::string addresses=std::string(lan.toString().c_str())+"/"+ap.toString().c_str();
    if(api->local_hostname!=desired)api->previous_hostname=api->local_hostname;
    api->local_hostname=desired;api->nfc_hostname=canonical;
    if(!network.connected()&&!network.ap){api->mdns_ready=false;return;}
    if(now<mdns_retry)return;
    auto retry=[&](){api->mdns_ready=false;mdns_retry=now+5000;};
    // Keep one responder for the application's lifetime. A captured Mini crash
    // showed mdns_free freeing an invalid queued TX packet during AP shutdown.
    // The SDK already tracks interface changes; update names/aliases in place.
    if(!mdns){
        if(mdns_init()!=ESP_OK){retry();return;}
        mdns=true;published_hostname.clear();published_addresses.clear();
        Serial.println("[mdns] responder_started");
    }
    if(published_hostname!=desired){
        if(desired==canonical&&published_hostname!=canonical&&mdns_hostname_exists(canonical.c_str())){
            if(mdns_delegate_hostname_remove(canonical.c_str())!=ESP_OK){retry();return;}
        }
        if(mdns_hostname_set(desired.c_str())!=ESP_OK){retry();return;}
        WiFi.setHostname(desired.c_str());published_hostname=desired;
        published_addresses.clear();mdns_started=now;api->mdns_ready=false;
        Serial.println("[mdns] hostname_updated");
    }
    if(!mdns_service_ready){
        mdns_txt_item_t txt[]={{"path","/"}};
        if(mdns_service_add(nullptr,"_http","_tcp",80,txt,1)!=ESP_OK){retry();return;}
        mdns_service_ready=true;
    }
    if(published_addresses!=addresses){
        if(canonical!=desired){
            mdns_ip_addr_t first{};first.addr.type=ESP_IPADDR_TYPE_V4;
            first.addr.u_addr.ip4.addr=static_cast<std::uint32_t>(network.connected()?lan:ap);
            const auto error=mdns_hostname_exists(canonical.c_str())?
                mdns_delegate_hostname_set_address(canonical.c_str(),&first):mdns_delegate_hostname_add(canonical.c_str(),&first);
            if(error!=ESP_OK){retry();return;}
        }
        published_addresses=addresses;mdns_started=now;api->mdns_ready=false;
        Serial.println("[mdns] interfaces_updated");
    }
    if(now-mdns_started<1000)return;
    char actual[MDNS_NAME_BUF_LEN]{};
    if(mdns_hostname_get(actual)!=ESP_OK){api->mdns_ready=false;return;}
    if(published_hostname!=actual){
        api->mdns_ready=false;
        if(!saved_settings->mdns_conflict){
            Settings candidate=*saved_settings;candidate.mdns_conflict=true;
            if(identity_store->save(candidate))*saved_settings=std::move(candidate);
            mdns_retry=now+5000;
        }else{
            // Retry the same unique name without discarding the responder.
            published_hostname.clear();mdns_retry=now+60000;
        }
        return;
    }
    if(now-mdns_started>=5000&&!mdns_hostname_exists(canonical.c_str())){
        published_addresses.clear();retry();return;
    }
    api->mdns_ready=now-mdns_started>=5000;
}

void respond(int status, const char* type, const std::uint8_t* data, std::size_t size, const char* encoding = nullptr, const char* location = nullptr, unsigned preview_seconds=0) {
    const char* reason = status == 200 ? "OK" : status == 302 ? "Found" : status == 400 ? "Bad Request" : status == 403 ? "Forbidden" : status == 404 ? "Not Found" : status == 405 ? "Method Not Allowed" : status == 409 ? "Conflict" : "Service Unavailable";
    response_header = "HTTP/1.1 " + std::to_string(status) + " " + reason + "\r\nContent-Type: " + type + "\r\nContent-Length: " + std::to_string(size) +
        "\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\nContent-Security-Policy: default-src 'self'; script-src 'self'; style-src 'self'; connect-src 'self' https://photon.komoot.io https://basemaps.cartocdn.com https://tile.openstreetmap.org; img-src 'self' blob:; object-src 'none'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'\r\n";
    if (encoding) response_header += std::string("Content-Encoding: ") + encoding + "\r\n";
    if (location) response_header += std::string("Location: ") + location + "\r\n";
    if(preview_seconds)response_header += "X-PlaneSlate-Preview-TTL: "+std::to_string(preview_seconds)+"\r\n";
    response_header += "\r\n";
    body_data = data; body_size = size; body_offset = header_offset = 0; serving = true;
}
void json_reply(int status, const std::string& body) {
    dynamic_body = body; respond(status, "application/json; charset=utf-8", reinterpret_cast<const std::uint8_t*>(dynamic_body.data()), dynamic_body.size());
}
void json_reply(int status,std::string&& body){
    dynamic_body=std::move(body);respond(status,"application/json; charset=utf-8",reinterpret_cast<const std::uint8_t*>(dynamic_body.data()),dynamic_body.size());
}
SetupResponse today_poster(const Settings& settings){
    const auto snapshot=read_today_highlights();
    const auto utc=std::time(nullptr);
    std::tm local{};
    char day[16]={};
    if(!settings.today_over_enabled||!settings.location||!local_device_time(settings.timezone_name,utc,local)||
       !std::strftime(day,sizeof(day),"%Y-%m-%d",&local)||!snapshot||snapshot->rows.empty()||snapshot->day!=day||
       snapshot->scope!=daily_highlight_scope(*settings.location,settings.radius,settings.timezone_name))
        return {409,R"({"error":"No daily highlights available yet."})"};

    JsonDocument doc;
    doc["location"]=settings.location_name;doc["day"]=snapshot->day;
    doc["imperial"]=settings.imperial;doc["german"]=settings.language=="de";
    auto rows=doc["rows"].to<JsonArray>();
    std::size_t pixels=0;
    for(const auto& item:snapshot->rows){
        const auto& a=item.aircraft;
        auto row=rows.add<JsonObject>();
        row["kind"]=highlight_kind_key(item.kind);
        row["airline"]=item.airline_name.empty()?a.airline_icao:item.airline_name;
        row["type"]=item.type_name.empty()?a.type_icao:item.type_name;
        row["registration"]=a.registration;
        row["callsign"]=a.callsign;
        row["distance_km"]=item.distance_km;
        char time[10]={};
        if(local_device_time(settings.timezone_name,item.closest_at,local))std::strftime(time,sizeof(time),"%H:%M",&local);
        row["time"]=time;
        if(item.image){
            row["width"]=item.image->width;row["height"]=item.image->height;
            pixels+=std::size_t(item.image->width)*item.image->height;
        }
    }
    std::string json;
    serializeJson(doc,json);
    if(json.empty()||json.size()>8192||pixels>plus_today_lead_art_width*plus_today_lead_art_height+2*plus_today_side_art_width*plus_today_side_art_height)return {503,R"({"error":"Poster unavailable."})"};
    std::string wire;
    wire.resize(4+json.size()+pixels*4);
    const auto length=std::uint32_t(json.size());
    for(unsigned i=0;i<4;++i)wire[i]=char(length>>(8*i));
    std::copy(json.begin(),json.end(),wire.begin()+4);
    auto cursor=wire.begin()+4+json.size();
    for(const auto& row:snapshot->rows)if(row.image){
        const auto& image=*row.image;
        for(std::size_t i=0;i<std::size_t(image.width)*image.height;++i){
            const auto rgba=image.pixels[i];
            for(int shift=24;shift>=0;shift-=8)*cursor++=char(rgba>>shift);
        }
    }
    return {200,std::move(wire)};
}
void route(Millis now) {
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
    if(network.connected()&&client.localIP()==WiFi.localIP())hosted_note_station_activity();
#endif
    const auto& request = parser.request();
    if (request.path.compare(0, 5, "/api/") == 0) { auto result = api->handle(request, now); if((request.path=="/api/places"||request.path=="/api/airports")&&result.status==202){place_pending=true;return;}
        if(request.path=="/api/display-frame"&&result.status==200){
            const char* encoding=nullptr;
            const auto accepted=request.headers.find("accept-encoding");
            if(accepted!=request.headers.end()&&ui::display_accepts_deflate(accepted->second)&&compress_display_image())
                encoding="deflate";
            respond(200,"application/octet-stream",display_image,display_image_bytes,encoding);return;
        }
        if(request.path=="/api/today-poster"&&result.status==200){
            dynamic_body=std::move(result.body);
#if defined(PLANESLATE_MINI)
            sending_today_poster=true;
#endif
            respond(200,"application/octet-stream",reinterpret_cast<const std::uint8_t*>(dynamic_body.data()),dynamic_body.size());return;
        }
        if(request.path=="/api/map-preview"&&result.status==200){dynamic_body=std::move(result.body);respond(200,"image/png",reinterpret_cast<const std::uint8_t*>(dynamic_body.data()),dynamic_body.size(),nullptr,nullptr,result.preview_seconds);return;}
        json_reply(result.status, std::move(result.body)); return; }
    auto host = request.headers.find("host");
    if (request.method != "GET") { json_reply(405, "{\"error\":\"Method not supported\"}"); return; }
    if (host == request.headers.end() || !api->host_allowed(host->second)) {
        if (provisioning.ap_active()) respond(302, "text/plain", nullptr, 0, nullptr, "http://192.168.4.1/");
        else json_reply(403, "{\"error\":\"Use planeslate.local\"}");
        return;
    }
    if(request.path=="/cities.json") {
        if(!request_places_download()){json_reply(503,"{\"error\":\"Offline places unavailable\"}");return;}
        places_download_waiting=true;return;
    }
    struct Asset { const char* path; const char* mime; const std::uint8_t* begin; const std::uint8_t* end; };
    const Asset assets[] = {{"/", "text/html; charset=utf-8", page_start, page_end}, {"/app.js", "text/javascript; charset=utf-8", script_start, script_end},
        {"/place-search.js", "text/javascript; charset=utf-8", place_script_start, place_script_end},
        {"/health-ui.js", "text/javascript; charset=utf-8", health_script_start, health_script_end},
        {"/timezone-lookup.js", "text/javascript; charset=utf-8", zone_script_start, zone_script_end},
        {"/style.css", "text/css; charset=utf-8", style_start, style_end}, {"/airports.json", "application/json; charset=utf-8", airports_start, airports_end}, {"/timezones.json", "application/json; charset=utf-8", zones_start, zones_end}, {"/look-catalog.json", "application/json; charset=utf-8", look_catalog_start, look_catalog_end},
        {"/planeslate-logo.svg", "image/svg+xml", poster_logo_start, poster_logo_end}};
    for (const auto& asset : assets) if (request.path == asset.path) { respond(200, asset.mime, asset.begin, asset.end - asset.begin, "gzip"); return; }
    if (request.path == "/setup-qr.svg") { dynamic_body = setup_qr_svg(); respond(200, "image/svg+xml", reinterpret_cast<const std::uint8_t*>(dynamic_body.data()), dynamic_body.size()); return; }
    respond(302, "text/plain", nullptr, 0, nullptr, "/");
}
void disconnect() {
    if(places_download_waiting||places_body.data)cancel_places_download();
    places_download_waiting=false;places_body={};
    if(display_image){heap_caps_free(display_image);display_image=nullptr;display_image_bytes=0;}
    next_display_chunk=0;
#if defined(PLANESLATE_MINI)
    sending_today_poster=false;
#endif
    place_pending=false;place_search.cancel();
    client.stop(); parser = {}; serving = false; dynamic_body.clear(); response_header.clear(); body_data = nullptr;
}
std::size_t send_bytes(const std::uint8_t* data, std::size_t size) {
    const int result = ::send(client.fd(), data, size, MSG_DONTWAIT);
    if (result >= 0) return static_cast<std::size_t>(result);
#if defined(PLANESLATE_MINI)
    // A large poster can temporarily exhaust the hosted network's send buffers.
    if (sending_today_poster && (errno == ENOMEM || errno == ENOBUFS)) return 0;
#endif
    if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) disconnect();
    return 0;
}
}
bool local_device_time(const std::string& timezone,std::time_t utc,std::tm& out){
    if(utc<1704067200||!time_mutex)return false;
    const auto rule=timezone_for_time(timezone,utc);if(rule.empty())return false;
    xSemaphoreTake(time_mutex,portMAX_DELAY);
    const bool ok=setenv("TZ",rule.c_str(),1)==0;
    if(ok)tzset();
    const bool converted=ok&&localtime_r(&utc,&out);
    xSemaphoreGive(time_mutex);return converted;
}
void start_setup(SettingsStore& store, Settings& settings, ReadStatus status, Product product, Millis now) {
    if(!time_mutex)time_mutex=xSemaphoreCreateMutex();
    // getSketchSize() calls esp_image_verify() and hashes the whole image.
    // Run once before Wi-Fi/HTTPS workers exist: repeated image verification
    // races the P4 SHA peripheral with TLS and triggered sha_hal assertions.
    health_facts.firmware_bytes=ESP.getSketchSize();
    health_facts.ota_free=ESP.getFreeSketchSpace();
    saved_settings = &settings;
    identity_store=&store;identity_product=product;
    char stable_id[13];std::snprintf(stable_id,sizeof(stable_id),"%012llx",static_cast<unsigned long long>(ESP.getEfuseMac())&0xffffffffffffULL);
    hardware_id=stable_id;
    diagnostic_salt=esp_random();
    health_facts.reset_reason=reset_reason();health_facts.chip_revision=ESP.getChipRevision();
    health_facts.chip_compatible=std::string(ESP.getChipModel())==(product.layout==Layout::compact?"ESP32-S3":"ESP32-P4");
    AuditTrigger boot_trigger=status==ReadStatus::missing?AuditTrigger::first_run:AuditTrigger::startup;
    Preferences health_record;
    if(health_record.begin("ps-health",false)){
        const auto previous=health_record.getString("firmware","");
        if(status!=ReadStatus::missing&&previous!=firmware_version)boot_trigger=AuditTrigger::firmware_update;
        const unsigned old_boots=health_record.getUInt("boots",0),old_crashes=health_record.getUInt("crashes",0);
        const unsigned boots=old_boots==UINT32_MAX?old_boots:old_boots+1;
        const bool crash=health_facts.reset_reason==ResetReason::panic||health_facts.reset_reason==ResetReason::watchdog;
        const unsigned crashes=old_crashes==UINT32_MAX?old_crashes:old_crashes+(crash?1:0);
        if(health_record.putUInt("boots",boots)==sizeof(unsigned))health_facts.boot_count=boots;
        if(health_record.putUInt("crashes",crashes)==sizeof(unsigned))health_facts.crash_count=crashes;
        if(previous!=firmware_version)health_record.putString("firmware",firmware_version);health_record.end();
    }
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
    // The hosted radio starts asynchronously. Initialize local TCP/IP and its
    // mailbox first, before either the radio worker or the HTTP server exists.
    if(!local_network_startup.start([]{return Network.begin();})){
        Serial.println("[network-startup] Local TCP/IP unavailable; network services were not started");
        return;
    }
#endif
    WiFi.persistent(false); WiFi.setAutoReconnect(false); WiFi.setHostname(resolved_hostname(product,settings,hardware_id).c_str());
    WiFi.setSleep(false);
    WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
        if(event==ARDUINO_EVENT_WIFI_STA_STOP||event==ARDUINO_EVENT_WIFI_STA_LOST_IP)health_connected_at=0;
        if(event==ARDUINO_EVENT_WIFI_AP_START||event==ARDUINO_EVENT_WIFI_AP_STOP){
            network.ap_clients.store(0);
            Serial.printf("[wifi-ap] %s\n",event==ARDUINO_EVENT_WIFI_AP_START?"started":"stopped");
        }
        if(event==ARDUINO_EVENT_WIFI_AP_STACONNECTED){
            network.ap_clients.fetch_or(1u<<std::min<unsigned>(info.wifi_ap_staconnected.aid,31));
            Serial.println("[wifi-ap] phone associated");
        }
        if(event==ARDUINO_EVENT_WIFI_AP_STADISCONNECTED){
            network.ap_clients.fetch_and(~(1u<<std::min<unsigned>(info.wifi_ap_stadisconnected.aid,31)));
            Serial.println("[wifi-ap] phone disconnected");
        }
        if(event==ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED){++network.ap_leases;Serial.println("[wifi-ap] DHCP address assigned");}
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_MICRO) || defined(PLANESLATE_PLUS)
        if(event==ARDUINO_EVENT_WIFI_STA_CONNECTED)network.mesh_associated(info.wifi_sta_connected.bssid);
#endif
        if (event == ARDUINO_EVENT_WIFI_STA_CONNECTED)
            Serial.printf("[wifi-associated] radio=%08lx channel=%u auth=%u\n",radio_alias(info.wifi_sta_connected.bssid),info.wifi_sta_connected.channel,static_cast<unsigned>(info.wifi_sta_connected.authmode));
        if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED){
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_MICRO) || defined(PLANESLATE_PLUS)
            network.mesh_failed(info.wifi_sta_disconnected.bssid,info.wifi_sta_disconnected.reason);
#endif
            ++health_disconnects;health_last_disconnect=info.wifi_sta_disconnected.reason;health_connected_at=0;
            Serial.printf("[wifi-disconnect] reason=%u\n", info.wifi_sta_disconnected.reason);
            Serial.printf("[wifi-lost-peer] radio=%08lx reason=%u rssi=%d\n",radio_alias(info.wifi_sta_disconnected.bssid),info.wifi_sta_disconnected.reason,info.wifi_sta_disconnected.rssi);
        }
        if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
            if(health_seen_ip.exchange(true))++health_reconnects;health_connected_at=millis();
            network.attempts.store(0);
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_MICRO) || defined(PLANESLATE_PLUS)
            network.mesh_got_ip();
#endif
            Serial.println("[wifi-connected] station received IP");
        }
    });
    provisioning.begin(settings, status, now);
    char nonce[33];
    for (unsigned i = 0; i < 4; ++i) std::snprintf(nonce + i * 8, 9, "%08lx", static_cast<unsigned long>(esp_random()));
    api = std::make_unique<SetupApi>(store, settings, provisioning, product, nonce); api->storage_status(status);
    api->status_extension=[](JsonObject status){
        LiveryCacheMetrics liveries;if(read_livery_cache_metrics(liveries)){auto cache=status["livery_image_cache"].to<JsonObject>();cache["bytes"]=liveries.bytes;cache["entries"]=liveries.entries;cache["hits"]=liveries.hits;cache["misses"]=liveries.misses;cache["evictions"]=liveries.evictions;cache["prefetched"]=liveries.prefetched;cache["ui_ready"]=liveries.ui_ready;}
        status["place_search_mode"]=place_index.ready()?"indexed":place_index.warming()?"warming":"streaming";status["place_index_bytes"]=place_index.bytes();
        StatisticsPreviewMetrics previews;if(read_statistics_preview_metrics(previews)){
            auto cache=status["statistics_preview_cache"].to<JsonObject>();cache["bytes"]=previews.bytes;cache["entries"]=previews.entries;cache["peak_bytes"]=previews.peak_bytes;cache["pinned_targets"]=previews.pinned_targets;cache["pinned_entries"]=previews.pinned_entries;cache["pinned_images"]=previews.pinned_images;
            cache["hits"]=previews.hits;cache["misses"]=previews.misses;cache["negative_hits"]=previews.negative_hits;cache["loads"]=previews.loads;cache["prefetched"]=previews.prefetched;cache["evictions"]=previews.evictions;cache["invalidations"]=previews.invalidations;cache["load_us"]=previews.load_us;cache["max_load_us"]=previews.max_load_us;
            auto pinned=cache["pinned"].to<JsonArray>();for(const auto& item:previews.pinned){auto row=pinned.add<JsonObject>();row["key"]=item.key;row["state"]=item.state;row["image"]=item.image;row["source"]=item.source;}
        }
        RouteEnrichmentHealth routes;RainRadarHealth rain;
        if(read_enrichment_health(routes,rain)){
            auto route=status["route_enrichment"].to<JsonObject>();route["visible"]=routes.visible;route["available"]=routes.available;route["queue"]=routes.queue;route["cache_hits"]=routes.cache_hits;route["vrs_local_hits"]=routes.local_hits;route["vrs_online_hits"]=routes.online_hits;route["fallbacks"]=routes.fallbacks;route["failures"]=routes.failures;
            auto weather=status["weather_radar"].to<JsonObject>();weather["source"]="LibreWXR";weather["frame"]=rain.frame;weather["last_successful_update"]=rain.last_update;weather["last_metadata_check"]=rain.last_metadata;weather["cached_tiles"]=rain.cached_tiles;weather["cache_bytes"]=rain.cache_bytes;weather["memory_bytes"]=rain.memory_bytes;weather["download_failures"]=rain.failures;weather["cache_hits"]=rain.cache_hits;weather["error"]=rain.error;
            auto colors=weather["color_schemes"].to<JsonArray>();for(const auto& color:rain.colors){auto row=colors.add<JsonObject>();row["id"]=color.first;row["name"]=color.second;}
        }
        const auto rpc=hosted_rpc_health();auto radio=status["wifi_rpc"].to<JsonObject>();
        #if defined(PLANESLATE_PLUS) || defined(PLANESLATE_MINI)
        radio["serialized"]=true;
#else
        radio["serialized"]=false;
#endif
        radio["calls"]=rpc.calls;radio["failures"]=rpc.failures;radio["consecutive_failures"]=rpc.consecutive_failures;radio["last_ok_ms"]=rpc.last_ok_ms;radio["inflight_ms"]=rpc.inflight_ms;radio["recoveries"]=rpc.recoveries;radio["recovery_reason"]=rpc.recovery_reason;
#if defined(PLANESLATE_PLUS) || defined(PLANESLATE_MINI)
        const auto rx=hosted_rx_health();
        radio["rx_dma_psram_allocations"]=rx.psram_count;
        radio["rx_dma_fallbacks"]=rx.fallback_count;
        radio["rx_dma_failures"]=rx.failed_count;
        radio["rx_dma_last_bytes"]=rx.last_bytes;
        const auto evidence=hosted_recovery_evidence();
        if(evidence.available){
            auto previous=radio["previous_recovery"].to<JsonObject>();
            previous["rpc"]=evidence.request;
            previous["disconnect_reason"]=evidence.disconnect_reason;
            previous["failed_requests"]=evidence.failed_requests;
            previous["rx_dma_failures"]=evidence.rx_failures;
            previous["largest_dma_block"]=evidence.largest_dma_block;
            previous["uptime_ms"]=evidence.uptime_ms;
            previous["last_response_ms"]=evidence.last_response_ms;
            previous["last_data_ms"]=evidence.last_data_ms;
            previous["request_started_ms"]=evidence.request_started_ms;
        }
#endif
        auto network=status["network_diagnostics"].to<JsonObject>();const auto traffic=traffic_network_diagnostics();
#if defined(PLANESLATE_MINI)
        status["radar_intermediate_frames"]=ui_health().radar_intermediate_frames;
#endif
        network["uptime_ms"]=millis();const auto peer=planeslate::esp::network.peer(millis());
        if(peer){network["wifi_rssi_dbm"]=peer->rssi;network["wifi_channel"]=peer->primary;network["wifi_radio_alias"]=radio_alias(peer->bssid);}
        else network["wifi_rssi_dbm"]=nullptr;
        network["wifi_roaming_switches"]=planeslate::esp::network.roaming_switches.load();
        network["internal_free"]=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
        network["internal_largest"]=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
        network["internal_minimum"]=heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
        network["internal_dma_free"]=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
        network["internal_dma_largest"]=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_DMA);
        network["psram_free"]=heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
        network["traffic_attempts"]=traffic.attempts;network["traffic_failures"]=traffic.failures;
        network["traffic_consecutive_failures"]=traffic.consecutive_failures;network["traffic_http"]=traffic.http;network["traffic_tls"]=traffic.tls;
        network["traffic_attempted_at_ms"]=traffic.attempted_at;network["traffic_duration_ms"]=traffic.duration_ms;
        network["traffic_internal_free"]=traffic.internal_free;network["traffic_internal_largest"]=traffic.internal_largest;
    };
    api->status_observer=[](){api->health.observe_memory(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT),millis(),MemorySamplePhase::web_status);};
    api->health.automatic_trigger(boot_trigger);
    api->places_action=[](const std::string& query){return begin_places(query,false);};
    api->airports_action=[](const std::string& query){return begin_places(query,true);};
    api->local_hostname=resolved_hostname(product,settings,hardware_id);api->nfc_hostname=nfc_hostname(product,hardware_id);
    api->livery_action=livery_update_action;
    api->content_action=content_update_action;
    api->private_livery_action=private_livery_upload_action;
    api->private_livery_types_action=[](){
        JsonDocument doc;doc["schema"]=1;auto types=doc["types"].to<JsonArray>();
        for(std::size_t i=0;i<reference::mappings.type_count;++i){const auto& type=reference::mappings.types[i];auto row=types.add<JsonArray>();row.add(type.icao);row.add(type.display);}
        if(doc.overflowed())return SetupResponse{503,"{\"error\":\"Aircraft type list unavailable\"}"};
        std::string raw;raw.reserve(measureJson(doc));serializeJson(doc,raw);return SetupResponse{200,std::move(raw)};
    };
    api->catalog_action=catalog_update_action;
    api->firmware_action=coordinated_firmware_action;
    api->update_all_action=update_all_action;
    api->maintenance_busy=firmware_update_busy;
    api->display_action=[](){
        if(usb_sd_active()||livery_update_busy()||firmware_update_busy())return SetupResponse{409,"{\"error\":\"Preview paused during installation.\"}"};
        static Millis last_capture=0;
        const auto now=static_cast<Millis>(esp_timer_get_time()/1000);
        if(last_capture&&now-last_capture<2000)return SetupResponse{429,"{\"error\":\"Wait before refreshing the preview.\"}"};
        display_image=capture_display(display_image_bytes);
        if(!display_image)return SetupResponse{503,"{\"error\":\"Display preview unavailable.\"}"};
        last_capture=now;return SetupResponse{200,{}};
    };
    api->today_poster_action=[&settings](){return today_poster(settings);};
    api->map_preview_start=start_map_preview;api->map_preview_result=read_map_preview;
    api->livery_profile_action=planeslate::esp::livery_profile_action;
    api->route_profile_action=planeslate::esp::route_profile_action;
    server.begin();
    usb_input_started=start_usb_input();
    if(!usb_input_started)Serial.println("[usb-input] Receive task unavailable");
    Serial.println("Setup: join PLANESLATE-Setup when available, then open http://192.168.4.1/.");
}
void tick_setup(Millis now) {
    expire_map_preview(now);
    if (!api || !saved_settings) return;
    TransferProgress installation;
    const bool installing=usb_sd_active()||livery_update_progress(installation)||firmware_update_progress(installation);
    network.peer_paused.store(installing);
    if(now>=next_health_sample){
        next_health_sample=now+1000;auto& f=health_facts;f.uptime=now;f.maintenance=installing;
        f.heap_total=heap_caps_get_total_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);f.heap_free=heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
        f.heap_minimum=heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);f.heap_largest=heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
        f.psram_total=heap_caps_get_total_size(MALLOC_CAP_SPIRAM);f.psram_free=heap_caps_get_free_size(MALLOC_CAP_SPIRAM);f.psram_minimum=heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM);
        f.wifi=network.connected();f.ip=f.wifi&&WiFi.localIP()!=IPAddress(0,0,0,0);
        f.gateway_configured=f.wifi&&WiFi.gatewayIP()!=IPAddress(0,0,0,0);f.dns_configured=f.wifi&&WiFi.dnsIP(0)!=IPAddress(0,0,0,0);
        const auto peer=network.peer(now);f.rssi=peer?std::optional<int>(peer->rssi):std::nullopt;f.reconnects=health_reconnects.load();f.disconnects=health_disconnects.load();
        f.disconnect_reason=f.disconnects?std::optional<int>(health_last_disconnect.load()):std::nullopt;
        const auto connected=health_connected_at.load();f.connected_seconds=f.wifi&&connected?std::optional<Millis>((static_cast<std::uint32_t>(millis())-connected)/1000):std::nullopt;
        const auto utc=std::time(nullptr);f.time_synced=utc>=1704067200;if(f.time_synced&&!f.restart_utc)f.restart_utc=static_cast<std::uint64_t>(utc)-now/1000;
        f.configured=!saved_settings->ssid.empty()&&saved_settings->location.has_value();f.configuration_valid=api->configuration_readable()&&valid_settings(*saved_settings);
        f.location_valid=saved_settings->location&&valid_position(*saved_settings->location);
        f.timezone_valid=!saved_settings->timezone_name.empty()&&!timezone_for_time(saved_settings->timezone_name,f.time_synced?utc:1800000000).empty();
        f.map_valid=saved_settings->map_style=="osm"||!(stadia_style(saved_settings->map_style)?saved_settings->stadia_api_key:saved_settings->carto_api_key).empty();
        f.storage=api->diagnostics.health_storage;f.traffic_sampled=api->diagnostics.traffic_sampled;f.traffic_valid=api->diagnostics.traffic_last_attempt_ok;f.data_age_seconds=api->diagnostics.traffic_age_seconds;f.aircraft=api->diagnostics.aircraft;
        const auto traffic=traffic_network_diagnostics();f.traffic_provider=traffic.fi?"adsb_fi":"adsb_lol";f.requests=traffic.attempts;f.failures=traffic.failures;f.consecutive_errors=traffic.consecutive_failures;f.http=traffic.http;f.tls=traffic.tls;f.response_ms=traffic.duration_ms;f.provider_history=traffic.history;
        const auto display=ui_health();f.display_ready=display.display;f.touch_ready=display.touch;f.page=display.page;f.brightness=display.brightness;f.tracking=display.tracking;f.sleeping=display.sleeping;
        f.night_enabled=display.night_enabled;f.night_time_valid=display.night_time_valid;f.night_mode=display.night_mode;f.night_scheduled=display.night_scheduled;
        f.render_count=display.count;f.render_errors=display.errors;f.refresh_seconds=display.sleeping?300:saved_settings->receiver_mode=="external"?30:1;
        if(display.count){f.last_render_us=display.last_us;f.mean_render_us=display.mean_us;}
        if(!installing&&now>=next_update_sample){next_update_sample=now+15000;f.firmware_update_state=update_state(firmware_update_action("{\"op\":\"status\"}").body);f.asset_update_state=update_state(content_update_action("{\"op\":\"status\"}").body);}
        api->health.update(f);
    }
    if(!installing&&place_index.warming()){
        const auto until=micros()+20000;
        do{if(place_index.warm_step()){Serial.printf("[places] index_ready=%u bytes=%u\n",place_index.ready(),static_cast<unsigned>(place_index.bytes()));break;}}while(static_cast<std::int32_t>(micros()-until)<0);
    }
#if defined(PLANESLATE_WIFI_SELFTEST)
    // Deliberate tests exist only in the temporary test image, never final firmware.
    static RTC_NOINIT_ATTR unsigned test_magic,test_stage,test_reconnects;
    if(test_magic!=0x57544632){test_magic=0x57544632;test_stage=0;}
    if(!installing&&test_stage==0&&network.connected()&&now>=180000){
        test_stage=1;test_reconnects=health_reconnects.load();network.cancel_connect();
        Serial.println("[wifi-selftest] PlaneSlateWifiSelftest station disconnect injected");
    }else if(!installing&&test_stage==1&&network.connected()&&health_reconnects.load()>test_reconnects){
        test_stage=2;Serial.println("[wifi-selftest] station reconnected without host restart");
    }else if(!installing&&test_stage==2&&network.connected()&&now-health_connected_at.load()>=15000){
        test_stage=3;hosted_test_begin_fault();
    }
#endif
    // Allow recovery when both control requests and station data have stalled.
    const bool recovery_blocked=installing||place_pending||network.setup_client_active()||client.connected();
    if(const auto reason=hosted_recovery_due(static_cast<Millis>(esp_timer_get_time()/1000),
                                             health_seen_ip.load(),recovery_blocked,network.connected())){
        hosted_record_recovery(reason,health_last_disconnect.load());
        Serial.printf("[wifi-recovery] control path unresponsive, reason=%u; preserving settings and restarting\n",reason);
        ESP.restart();
    }
    provisioning.tick(*saved_settings, now);
    const auto connection_phase=provisioning.phase();
    if(network.maintain_roaming(now,installing||place_pending||client.connected(),connection_phase=="setup"||connection_phase=="network_error"))provisioning.queue_connect(now,false);
    if(network.ap&&millis()-network.ap_checked>=5000){network.ap_checked=millis();network.ap_health();}
    // Settings and Wi-Fi controls stay on their original owner task. The USB
    // receive task only queues them and continues draining the hardware FIFO.
    std::string usb_setup;
    if(take_usb_setup(usb_setup)){
        if(auto reply=api->usb_preferences(usb_setup,now))Serial.printf("\n@PS1 %s\n",reply->c_str());
    }
    const auto console=take_usb_console();
    if(console&1u){
            network.ap_health(true);
            network.station_diagnostic();
            const auto peer=network.peer(now);
            Serial.printf("[wifi-state] phase=%s ap=%d station=%d has_ip=%d rssi=%d\n",provisioning.phase().c_str(),network.ap.load(),static_cast<int>(WiFi.status()),network.connected(),peer?peer->rssi:0);
            Serial.printf("[wifi-network] ip=%s gateway=%s dns0=%s dns1=%s heap=%u\n",WiFi.localIP().toString().c_str(),WiFi.gatewayIP().toString().c_str(),WiFi.dnsIP(0).toString().c_str(),WiFi.dnsIP(1).toString().c_str(),ESP.getFreeHeap());
            const auto traffic=traffic_network_diagnostics();
            Serial.printf("[traffic-network] attempts=%u failures=%u consecutive=%u http=%d tls=%d duration_ms=%u internal_free=%u internal_largest=%u\n",traffic.attempts,traffic.failures,traffic.consecutive_failures,traffic.http,traffic.tls,traffic.duration_ms,traffic.internal_free,traffic.internal_largest);
    }
    if(console&2u)provisioning.scan(true,now);
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
    // DNS stays on its original UI owner; radio worker only publishes AP state.
    static bool dns_ap=false;const bool active_ap=network.ap.load();
    if(active_ap!=dns_ap){if(active_ap)dns.start(53,"*",IPAddress(192,168,4,1));else dns.stop();dns_ap=active_ap;}
#endif
    if (network.ap) dns.processNextRequest();
    tick_identity(now);
    // Keep DHCP's primary DNS; provide a fallback only when the router supplies none.
    if(network.connected() && WiFi.dnsIP(1)==IPAddress(0,0,0,0))
        WiFi.STA.dnsIP(1,IPAddress(1,1,1,1));
    if (network.connected() && !time_started) {
        configTzTime("UTC0", "pool.ntp.org", "time.cloudflare.com"); time_started = true;
    }
    if (api->restart_due(now) && !serving) { ESP.restart(); return; }
    // Progress device searches even without a connected WebUI/browser, before
    // the HTTP accept/idle early returns. The UI owns this bounded work slice.
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
    if(device_place_pending){
        if(installing){
            device_place_pending=false;device_place_search.cancel();
            device_place_result=SetupResponse{503,R"({"error":"Installing files."})"};
        }else if(!place_pending&&device_place_search.step()){
            device_place_pending=false;
            device_place_result=device_place_search.failed()?
                SetupResponse{503,R"({"error":"Place search unavailable."})"}:SetupResponse{200,device_place_search.result()};
            device_place_search.cancel();
        }
    }
#endif
    if (!client.connected()) {
        disconnect(); client = server.accept();
        if (!client) return;
        client.setNoDelay(true); started = last_io = now;
    }
    Millis idle_limit=10000;
#if defined(PLANESLATE_MINI)
    if(display_image)idle_limit=3000;
#endif
    if (now - last_io > idle_limit || now - started > 60000) { disconnect(); return; }
    if(places_download_waiting){
        last_io=now;
        if(read_places_download(places_body)){
            places_download_waiting=false;
            if(places_body.data)respond(200,"application/json; charset=utf-8",places_body.data.get(),places_body.bytes,"gzip");
            else json_reply(503,"{\"error\":\"Offline places unavailable\"}");
        }
    }
    if(place_pending){
        last_io=now;
        if(installing){place_pending=false;place_search.cancel();json_reply(503,"{\"error\":\"Installing Files\"}");return;}
        // Bounded interactive work slice; keep USB, touch and Wi-Fi responsive
        // without spending most scan time yielding to unrelated full frames.
        const auto until=micros()+20000;
        do{
            if(place_search.step()){
                place_pending=false;
                if(place_search.failed())json_reply(503,"{\"error\":\"Place search unavailable\"}");
                else json_reply(200,place_search.result());
                break;
            }
        }while(static_cast<std::int32_t>(micros()-until)<0);
    }
    if (!serving&&!place_pending&&!places_download_waiting) {
        std::uint8_t bytes[1024];
        const auto available = client.available();
        if (available > 0) {
            const int count = client.read(bytes, std::min<int>(available, sizeof(bytes)));
            if (count > 0) {
                last_io = now;
                if (!parser.feed(reinterpret_cast<const char*>(bytes), count)) json_reply(400, "{\"error\":\"Invalid or oversized request\"}");
                else if (parser.complete()) route(now);
            }
        }
    }
    if (serving) {
        std::size_t wrote = 0;
        if (header_offset < response_header.size()) {
            wrote = send_bytes(reinterpret_cast<const std::uint8_t*>(response_header.data()) + header_offset, response_header.size() - header_offset); header_offset += wrote;
        } else if (body_offset < body_size) {
            std::size_t chunk=4096;
            bool pace_response=display_image!=nullptr;
#if defined(PLANESLATE_MINI)
            pace_response=pace_response||sending_today_poster;
#endif
            if(pace_response){
                if(now<next_display_chunk)return;
                // Give the radio time between image chunks.
                next_display_chunk=now+2;
                chunk=1460;
            }
            wrote=send_bytes(body_data+body_offset,std::min(chunk,body_size-body_offset));body_offset+=wrote;
        }
        if (wrote) last_io = now;
        if (header_offset == response_header.size() && body_offset == body_size) disconnect();
    }
}
bool setup_local_network_ready(){
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
    return local_network_startup.ready();
#else
    return true;
#endif
}
bool setup_ready(){return setup_local_network_ready()&&api&&static_cast<bool>(server)&&usb_input_started;}
SetupResponse device_settings_status(){return api?api->device_status():SetupResponse{503,"{}"};}
SetupResponse device_settings_action(const std::string& path,const std::string& body,Millis now){
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
    if(path=="/api/device-places"){
        if(firmware_update_busy()||livery_update_busy())return {409,R"({"error":"Installation in progress."})"};
        JsonDocument request;
        if(deserializeJson(request,body))return {400,R"({"error":"Invalid place query."})"};
        if(request["op"]=="status"){
            if(device_place_pending)return {202,"[]"};
            return device_place_result.value_or(SetupResponse{200,"[]"});
        }
        const auto query=request["q"].as<std::string>();
        if(query.size()<2||query.size()>80)return {400,R"({"error":"Enter at least two characters."})"};
        device_place_search.cancel();device_place_result.reset();
        auto reply=begin_places(query,false,device_place_search);
        device_place_pending=reply.status==202;
        return reply;
    }
#endif
    return api?api->device_action(path,body,now):SetupResponse{503,R"({"message":"Settings unavailable."})"};
}
bool setup_access_point_active(){return network.ap.load();}
bool setup_network_connected(){return setup_local_network_ready()&&network.connected();}
std::optional<Position> offline_airport_position(const std::string& code){return place_index.airport_position(code);}
std::optional<Position> offline_airport_mode_position(const std::string& code){
    if(auto indexed=offline_airport_position(code))return indexed;
    // Called only by the live-data worker. Do not interfere with the WebUI's own search.
    static std::string cached_code;static std::optional<Position> cached_position;
    if(code==cached_code)return cached_position;
    PlaceSearch search;
    if(!search.begin(code,{{airports_start,static_cast<std::size_t>(airports_end-airports_start)}}))return {};
    while(!search.step())vTaskDelay(1);
    if(search.failed())return {};
    cached_code=code;cached_position=search.airport_position(code);
    return cached_position;
}
bool place_search_pending(){return place_pending||places_download_waiting||places_body.data||place_index.warming();}
bool setup_response_pending(){return serving;}
void set_setup_diagnostics(const SetupDiagnostics& value) { if (api) api->diagnostics = value; }
} // namespace planeslate::esp
