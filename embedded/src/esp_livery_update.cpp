#include "esp_livery_update.hpp"
#include "esp_firmware_update.hpp"
#include "esp_usb_sd.hpp"
#include "esp_mini_diagnostics.hpp"
#include "esp_sd_read_cache.hpp"
#include "planeslate/update_plan.hpp"
#include <Preferences.h>
#include <memory>
#include "planeslate/content_update.hpp"
#include "planeslate/content_release.hpp"
#include "planeslate/json_helpers.hpp"
#include "product.hpp"
#include <Arduino.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <ctime>
#include <mutex>
#include "esp_release_stream.hpp"
namespace planeslate::esp {
namespace {
std::mutex lock;
struct UpdateState {
    std::string pending,feed_url,url,checksum,version,installed_version,state="idle",message="Noch kein Update geprueft.";
    std::size_t expected=0,progress=0;
    bool running=false;
    TransferProgress installation;
    bool installing=false;
    Millis finished_at=0;
    std::int64_t install_started_us=0;
    std::uint64_t elapsed_ms=0;
    unsigned sequence=0,installed_sequence=0;
};
UpdateState state; ContentRelease release; bool confirmed_first=false,installed_ready=false;
std::mutex plan_lock;bool automatic_pending=false;
std::int64_t last_success=0;
const std::string repo="https://github.com/PlaneSlate/liveries/releases/";
const std::string default_feed="https://liveries.planeslate.com/api/v1/content-updates";
bool allowed(const std::string& target){return target==default_feed||target.compare(0,repo.size(),repo)==0||target.rfind("https://github.com/PlaneSlate/planeslate/releases/download/content-",0)==0||target.rfind("https://release-assets.githubusercontent.com/",0)==0||target.rfind("https://objects.githubusercontent.com/",0)==0;}
bool open(HTTPClient& http,NetworkClientSecure& client,const std::string& original,std::size_t offset=0){
    std::string target=original;
    client.useBuiltinCACertBundle();client.setHandshakeTimeout(10);
    for(unsigned attempt=0;attempt<5;++attempt){
        if(!allowed(target))return false;
        http.setConnectTimeout(10000);http.setTimeout(15000);http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
        if(!http.begin(client,target.c_str()))return false;
        const char* headers[]={"Location","Transfer-Encoding","Content-Encoding","Content-Range"};http.collectHeaders(headers,4);
        http.addHeader("Accept-Encoding","identity");http.setUserAgent("PlaneSlate-Livery-Update/1");
        if(offset){const auto range="bytes="+std::to_string(offset)+"-";http.addHeader("Range",range.c_str());}
        int status=http.GET();if(status==(offset?206:200))return true;
        if(status!=301&&status!=302&&status!=307&&status!=308)return false;
        target=http.header("Location").c_str();http.end();
    }
    return false;
}
class Body:public Stream {
public:
    std::string data;bool bad=false;Millis start=millis();
    int available() override{return 0;}int read() override{return -1;}int peek() override{return -1;}void flush() override{}
    std::size_t write(std::uint8_t c) override{return write(&c,1);}
    std::size_t write(const std::uint8_t* p,std::size_t n) override {
        if(n>16384-data.size()||millis()-start>30000){bad=true;return 0;}
        data.append(reinterpret_cast<const char*>(p),n);return n;
    }
};
void set_status(const char* next,const std::string& message){std::lock_guard<std::mutex> guard(lock);state.state=next;state.message=message;}
void content_trace(const char* phase,std::size_t bytes=0){
    Serial.printf("[content-phase] at_ms=%lu phase=%s bytes=%u internal_free=%u internal_largest=%u psram_free=%u\n",
        static_cast<unsigned long>(millis()),phase,unsigned(bytes),
        unsigned(heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),
        unsigned(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)),
        unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)));
}
struct ContentBufferFree {void operator()(std::uint8_t* value) const {heap_caps_free(value);}};
struct Transfer {
    NetworkClientSecure client;HTTPClient http;
    ContentUpdate update;
    std::size_t bytes;
    Millis start=millis(),activity=start;
#if defined(PLANESLATE_PLUS)
    Millis reconnect_at=0;
    unsigned reconnects=0;
#endif
    // Keep this long-lived streaming buffer out of the fragmented internal
    // heap used by the WLAN transport. Do not fall back to that heap on failure.
    std::unique_ptr<std::uint8_t,ContentBufferFree> buffer{
        static_cast<std::uint8_t*>(heap_caps_malloc(16384,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT))};
    Transfer(std::size_t n,const std::string& hash):update("/sdcard",product.id,n,hash),bytes(n){
        update.progress([this](TransferProgress p){
            p.received=update.received();p.total=bytes;
            std::lock_guard<std::mutex> guard(lock);state.installation=p;
        });
    }
    ~Transfer(){http.end();}
};
bool open_payload(Transfer& t,const std::string& url){
    const auto offset=t.update.received();
    return open(t.http,t.client,url,offset)&&t.http.getSize()==static_cast<int>(t.bytes-offset)&&
           t.http.header("Transfer-Encoding").isEmpty()&&
           (t.http.header("Content-Encoding").isEmpty()||t.http.header("Content-Encoding")=="identity")&&
           (!offset||matches_release_tail(t.http.header("Content-Range").c_str(),offset,t.bytes));
}
std::unique_ptr<Transfer> transfer;
void complete_transfer(bool ok,const std::string& error){
    log_sd_read_cache();
    mini_diag::mark(mini_diag::Lane::data,mini_diag::Phase::update_cleanup);
    content_trace(ok?"complete":"failed");
    const auto now=std::time(nullptr);
    if(ok){Preferences records;if(records.begin("ps-updates",false)){records.putLong64("content-at",now);records.end();}}
    std::lock_guard<std::mutex> guard(lock);
    if(ok){last_success=now;state.installed_version=state.version;state.installed_sequence=state.sequence;state.state="installed";state.message="Liveries and catalogs successfully installed.";confirmed_first=false;}
    else{state.state="error";state.message=error;}
    state.installation.phase=ok?TransferPhase::complete:TransferPhase::failed;
    state.installing=false;state.finished_at=millis();
    if(state.install_started_us)state.elapsed_ms+=(esp_timer_get_time()-state.install_started_us)/1000;
    state.install_started_us=0;state.running=false;transfer.reset();
}
#if defined(PLANESLATE_PLUS)
bool resume_transfer(Transfer& t){
    if(t.reconnects>=8){complete_transfer(false,"Download could not resume. Previous data retained.");return false;}
    t.http.end();t.client.stop();
    ++t.reconnects;t.reconnect_at=millis()+5000;
    content_trace("download_reconnect",t.update.received());
    set_status("installing","Connection interrupted. Resuming the download...");
    return false;
}
#endif
bool pump_transfer(bool mounted){
    auto& t=*transfer;
    if(!mounted){complete_transfer(false,"SD card unavailable. Previous data retained.");return false;}
    const auto now=millis();
    if(now-t.start>1800000){complete_transfer(false,"Download timed out. Previous data retained.");return false;}
    const bool connected=WiFi.status()==WL_CONNECTED;
#if defined(PLANESLATE_PLUS)
    if(t.reconnect_at){
        if(static_cast<std::int32_t>(now-t.reconnect_at)<0)return false;
        std::string url;{std::lock_guard<std::mutex> guard(lock);url=state.url;}
        if(!connected||!open_payload(t,url))return resume_transfer(t);
        t.reconnect_at=0;t.activity=millis();
        content_trace("download_resumed",t.update.received());
        set_status("installing","Downloading verified liveries and catalogs to SD.");
    }else if(!connected||now-t.activity>20000)return resume_transfer(t);
#else
    if(!connected){complete_transfer(false,"Wi-Fi unavailable. Previous data retained.");return false;}
    if(now-t.activity>120000){complete_transfer(false,"Download timed out. Previous data retained.");return false;}
#endif
    mini_diag::mark(mini_diag::Lane::data,mini_diag::Phase::update_available);
    const auto available=t.client.available();
    if(available>0){
        const auto n=std::min({std::size_t(available),std::size_t(16384),t.bytes-t.update.received()});
        mini_diag::mark(mini_diag::Lane::data,mini_diag::Phase::update_read);
        const auto got=t.client.read(t.buffer.get(),n);
        if(got<=0){
#if defined(PLANESLATE_PLUS)
            if(!t.client.connected())return resume_transfer(t);
            return false;
#else
            complete_transfer(false,"Download interrupted.");return false;
#endif
        }
        mini_diag::mark(mini_diag::Lane::data,mini_diag::Phase::update_write);
        if(!t.update.write(reinterpret_cast<const char*>(t.buffer.get()),got,millis())){auto error=t.update.error();complete_transfer(false,error);return false;}
        // Time spent verifying or writing an SD file is not network inactivity.
        t.activity=millis();
        {std::lock_guard<std::mutex> guard(lock);state.progress=t.update.received();state.installation.received=state.progress;state.installation.phase=TransferPhase::receiving;}
    }else if(!t.client.connected()){
#if defined(PLANESLATE_PLUS)
        return resume_transfer(t);
#else
        complete_transfer(false,"Incomplete download. Previous data retained.");return false;
#endif
    }
    if(t.update.received()==t.bytes){
        // No more network bytes are needed. Release TLS and its buffers before
        // catalog verification and paired activation on the smaller Micro.
        t.http.end();t.client.stop();t.buffer.reset();
        mini_diag::mark(mini_diag::Lane::data,mini_diag::Phase::update_verify);
        const bool ok=t.update.finish(millis());const auto error=t.update.error();complete_transfer(ok,error);return ok;
    }
    // Return to the sole SD/traffic worker after each bounded chunk.
    return false;
}
SetupResponse update_action(const std::string& request){
    JsonDocument input,reply;
    if(!detail::parse(input,request)||input.size()!=1||!input["op"].is<const char*>())return {400,"{\"error\":\"Invalid action\"}"};
    std::lock_guard<std::mutex> guard(lock);
    const auto op=input["op"].as<std::string>();
    if(op=="check"||op=="install"){
        if(state.running||!state.pending.empty())return {409,"{\"error\":\"An update is already running.\"}"};
        if(op=="check"){state.feed_url=default_feed;state.url.clear();state.checksum.clear();state.version.clear();state.expected=0;state.sequence=0;release={};}
        else if(state.state!="available"||state.url.empty())return {409,"{\"error\":\"Check for updates first.\"}"};
        state.pending=op;state.state="queued";state.message="Waiting to access the SD card.";state.progress=0;state.install_started_us=0;state.elapsed_ms=0;
        state.installing=op=="install";state.finished_at=0;
        state.installation={TransferPhase::receiving,0,state.expected,0,0};
    }else if(op!="status")return {400,"{\"error\":\"Unknown action\"}"};
    reply["state"]=state.state;reply["message"]=state.message;reply["version"]=state.version;reply["installed_version"]=state.installed_version;
    reply["sequence"]=state.sequence;reply["installed_sequence"]=state.installed_sequence;
    reply["last_success"]=last_success;reply["bytes"]=state.expected;reply["received"]=state.progress;
    const char* phases[]={"idle","receiving","verifying","activating","complete","failed","cancelled"};
    reply["phase"]=phases[static_cast<unsigned>(state.installation.phase)];
    reply["checked_files"]=state.installation.checked;reply["total_files"]=state.installation.files;
    reply["elapsed_ms"]=state.install_started_us?state.elapsed_ms+static_cast<std::uint64_t>((esp_timer_get_time()-state.install_started_us)/1000):state.elapsed_ms;
    reply["changes_known"]=release.has_changes;
    if(release.has_changes){
        const char* categories[]={"registrations","airlines","logos","liveries","aircraft"};
        for(unsigned i=0;i<5;++i){auto row=reply["changes"][categories[i]];row["new"]=release.changes[i].added;row["changed"]=release.changes[i].changed;row["removed"]=release.changes[i].removed;}
    }
    std::string result;serializeJson(reply,result);return {200,result};
}
void load_installed(bool mounted){
    if(!mounted){std::lock_guard<std::mutex> guard(lock);installed_ready=false;confirmed_first=false;return;}
    SdTransfer storage("/sdcard");JsonDocument info;
    const bool valid=detail::parse(info,storage.command("{\"op\":\"info\"}",millis(),true))&&info["ok"]==true&&info["content_ready"]==true;
    std::lock_guard<std::mutex> guard(lock);installed_ready=valid;confirmed_first=valid&&info["content_first_install"]==true;
    if(valid){state.installed_version=confirmed_first?std::string{}:info["content_version"].as<std::string>();state.installed_sequence=confirmed_first?0:info["content_sequence"].as<unsigned>();}
}
}
bool livery_update_busy(){std::lock_guard<std::mutex> guard(lock);return state.running||!state.pending.empty();}
bool livery_update_progress(TransferProgress& result){
    std::lock_guard<std::mutex> guard(lock);
    if(!state.installing&&(!state.finished_at||millis()-state.finished_at>=4000))return false;
    result=state.installation;return true;
}
SetupResponse content_update_action(const std::string& wire){
    std::lock_guard<std::mutex> guard(plan_lock);JsonDocument input;
    if(!detail::parse(input,wire))return {400,"{\"error\":\"Invalid action\"}"};
    if(input["op"].as<std::string>().compare(0,7,"upload-")==0){
        if(livery_update_busy()||firmware_update_busy())return {409,"{\"error\":\"Another update is running\"}"};
        return local_content_upload(wire);
    }
    if(input["op"]!="status"&&(automatic_pending||firmware_update_busy()||usb_sd_active()))return {409,"{\"error\":\"Another update is running\"}"};
    return update_action(wire);
}
SetupResponse private_livery_upload_action(const std::string& wire){
    std::lock_guard<std::mutex> guard(plan_lock);
    if(automatic_pending||livery_update_busy()||firmware_update_busy())return {409,"{\"error\":\"Another update is running\"}"};
    return local_livery_upload(wire);
}
// Old UI endpoints use the same paired transaction; neither installs one component.
SetupResponse livery_update_action(const std::string& wire){return content_update_action(wire);}
SetupResponse catalog_update_action(const std::string& wire){return content_update_action(wire);}
SetupResponse coordinated_firmware_action(const std::string& wire){
    std::lock_guard<std::mutex> guard(plan_lock);JsonDocument input;
    if(!detail::parse(input,wire))return {400,"{\"error\":\"Invalid action\"}"};
    if(input["op"]!="status"&&input["op"]!="notice-later"&&(automatic_pending||livery_update_busy()||usb_sd_active()))return {409,"{\"error\":\"Another update is running\"}"};
    return firmware_update_action(wire);
}
SetupResponse update_all_action(const std::string& wire){
    JsonDocument input;if(!detail::parse(input,wire)||input.size()!=1||!input["op"].is<const char*>())return {400,"{\"error\":\"Invalid action\"}"};
    if(input["op"]=="status")return {200,"{\"state\":\"idle\",\"component\":-1,\"running\":false}"};
    return {409,"{\"error\":\"Use Update Liveries & Catalogs. Firmware updates remain separate.\"}"};
}
void tick_update_plan(bool mounted,bool online,bool awake,bool catalog,bool assets){
    (void)mounted;(void)online;(void)awake;(void)catalog;(void)assets;
    // Catalogs/assets are installed only by an explicit user action.
}
bool tick_livery_update(bool mounted){
    static bool versions_loaded=false;
    if(!mounted){versions_loaded=false;load_installed(false);}
    if(mounted&&!versions_loaded){load_installed(true);versions_loaded=true;}
    if(transfer)return pump_transfer(mounted);
    std::string op,source,sha;std::size_t bytes=0;
    {std::lock_guard<std::mutex> guard(lock);if(state.pending.empty())return false;
        op=state.pending;state.pending.clear();state.running=true;
        source=op=="check"?state.feed_url:state.url;sha=state.checksum;bytes=state.expected;}
    load_installed(mounted);
    bool ready,first;std::string installed;unsigned installed_sequence,sequence;
    {std::lock_guard<std::mutex> guard(lock);ready=installed_ready;first=confirmed_first;installed=state.installed_version;installed_sequence=state.installed_sequence;sequence=state.sequence;}
    if(!mounted)set_status("error","SD card unavailable.");
    else if(!ready)set_status("error","Cannot read active content. Previous data retained.");
    else if(op=="install"&&sequence<=installed_sequence)set_status("current","Liveries and catalogs are already installed or newer.");
    else if(WiFi.status()!=WL_CONNECTED||std::time(nullptr)<1704067200)set_status("error","Wi-Fi or valid time unavailable.");
    else if(op=="install"){
        content_trace("download_start",bytes);
        transfer.reset(new(std::nothrow) Transfer(bytes,sha));
        if(!transfer)set_status("error","Insufficient memory.");
        else{
            {std::lock_guard<std::mutex> guard(lock);state.install_started_us=esp_timer_get_time();}
            set_status("installing","Downloading verified liveries and catalogs to SD.");
            mini_diag::mark(mini_diag::Lane::data,mini_diag::Phase::update_open);
            if(!transfer->buffer||!open_payload(*transfer,source)){
                complete_transfer(false,"Invalid update download or size.");return false;
            }
            content_trace("download_open",bytes);
            return false;
        }
    }else{
        NetworkClientSecure client;HTTPClient http;set_status("checking","Checking for updates…");
        if(!open(http,client,source))set_status("error","Content update service unavailable. Please try again.");
        else{
            Body body;const int count=http.writeToStream(&body);ContentRelease result;
            if(count<0||body.bad||!content_update_manifest(body.data,content_product_id(product.id),installed,installed_sequence,first,result,std::string(product.id)=="plus_1280"))set_status("error","Invalid or incompatible content release.");
            else{std::lock_guard<std::mutex> guard(lock);release=std::move(result);state.url=release.url;state.checksum=release.checksum;state.expected=release.bytes;state.version=release.version;state.sequence=release.sequence;
                state.state=release.sequence>installed_sequence?"available":"current";state.message=state.state=="available"?"Update available":"Up to date";}
        }
        http.end();
    }
    {std::lock_guard<std::mutex> guard(lock);state.running=false;
        if(state.installing){state.installing=false;state.finished_at=millis();state.installation.phase=state.state=="current"?TransferPhase::complete:TransferPhase::failed;}}
    return false;
}
}
