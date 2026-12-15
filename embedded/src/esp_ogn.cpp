#include "esp_ogn.hpp"
#include "esp_services.hpp"
#include "planeslate/flarm.hpp"
#include <Arduino.h>
#include <NetworkClient.h>
#include <NetworkClientSecure.h>
#include <NetworkUdp.h>
#include <HTTPClient.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <algorithm>
#include <ctime>

namespace planeslate::esp {
namespace {
constexpr Millis refresh_interval=43200000;
constexpr Millis refresh_retry=900000;
constexpr Millis connection_idle=180000;
struct Request {
    OgnSettings settings;
    std::optional<Position> home;
    bool online=false;
    unsigned revision=0;
};
SemaphoreHandle_t lock=nullptr;
TaskHandle_t task=nullptr;
Request request;
OgnStatus health;
std::shared_ptr<const OgnDirectory> directory_snapshot;
std::shared_ptr<const std::vector<Aircraft>> published;
Millis now_ms(){return esp_timer_get_time()/1000;}
bool same_home(const std::optional<Position>& a,const std::optional<Position>& b){
    return a.has_value()==b.has_value()&&(!a||(a->latitude==b->latitude&&a->longitude==b->longitude));
}
Request read_request(){
    xSemaphoreTake(lock,portMAX_DELAY);
    auto out=request;
    xSemaphoreGive(lock);
    return out;
}
void publish(unsigned revision,OgnStatus status,std::shared_ptr<const std::vector<Aircraft>> data){
    xSemaphoreTake(lock,portMAX_DELAY);
    if(request.revision==revision){health=status;published=std::move(data);}
    xSemaphoreGive(lock);
}

class DirectoryDownload : public Stream {
public:
    explicit DirectoryDownload(unsigned revision):revision_(revision),started_(now_ms()){}
    using Print::write;
    size_t write(uint8_t byte) override{return write(&byte,1);}
    size_t write(const uint8_t* data,size_t size) override{
        if(now_ms()-started_>35000||read_request().revision!=revision_)return 0;
        for(size_t i=0;i<size;++i){
            const auto result=lines_.push(data[i]);
            if(result==OgnLines::Result::overflow||
               (result==OgnLines::Result::line&&!directory.line(lines_.line()))){ok=false;return i;}
            at_boundary_=result==OgnLines::Result::line;
        }
        return size;
    }
    int available() override{return 0;}
    int read() override{return -1;}
    int peek() override{return -1;}
    bool complete(){return ok&&at_boundary_&&directory.finish();}
    OgnDirectory directory;
private:
    OgnLines lines_;
    unsigned revision_;
    Millis started_;
    bool at_boundary_=false,ok=true;
};
std::shared_ptr<const OgnDirectory> download_directory(unsigned revision,const char*& error){
    // Cert-bundle validation and a streaming sink keep the bulk download off
    // the main traffic worker and avoid a second copy of the wire response.
    DirectoryDownload output(revision);
    error="Not enough PSRAM for the OGN directory";
    if(!output.directory.allocate())return {};
    NetworkClientSecure socket;
    socket.useBuiltinCACertBundle();
    socket.setHandshakeTimeout(4);
    HTTPClient http;
    http.setConnectTimeout(4000);
    http.setTimeout(4000);
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    error="OGN directory server unreachable";
    if(!http.begin(socket,"https://ddb.glidernet.org/download/"))return {};
    http.setUserAgent("PlaneSlate/1.0 (https://planeslate.com)");
    http.addHeader("Accept","text/plain");
    http.addHeader("Accept-Encoding","identity");
    const int code=http.GET();
    if(code==200){
        const auto written=http.writeToStream(&output);
        if(written>0&&output.complete())error="";
        else error="OGN directory download incomplete or invalid";
    }else if(code>0)error="OGN directory server refused the download";
    http.end();
    return !*error?std::make_shared<OgnDirectory>(std::move(output.directory)):nullptr;
}

class LocalReceiver {
public:
    void reset(){
        tcp_.stop();udp_.stop();lines_.clear();traffic_={};
        next_=last_wire_=0;listening_=false;failures_=0;
    }
    std::vector<Aircraft> snapshot(Millis now)const{return traffic_.snapshot(now);}
    void poll(const Request& request,OgnTracks& aprs,const OgnDirectory* directory,OgnStatus& status,Millis now){
        const auto& settings=request.settings;
        if(settings.source=="external"){
            status.receiver=OgnConnection::disabled;
            return;
        }
        if(settings.protocol=="flarm_hub"){
            if(now<next_)return;
            const auto base=settings.receiver+"/api/flarm/status/";
            const auto nav=http_.get_receiver(base+"navigation",4096);
            if(read_request().revision!=request.revision)return;
            const auto contacts=nav.status==200&&nav.error.empty()?http_.get_receiver(base+"aircraft",48*1024):HttpReply{};
            if(read_request().revision!=request.revision)return;
            const bool replied=contacts.status==200&&contacts.error.empty();
            const bool ready=replied&&traffic_.hub(nav.body,contacts.body,now_ms(),std::time(nullptr));
            status.receiver=replied?OgnConnection::connected:OgnConnection::error;
            status.receiver_error=ready?"":replied?"FLARM Hub needs a fresh GPS fix":"FLARM Hub request failed";
            next_=now_ms()+(replied?1000:ogn_retry_delay(failures_++,esp_random()));
            if(replied)failures_=0;
            return;
        }

        const bool udp=settings.protocol=="nmea_udp";
        const bool ogn_aprs=settings.protocol=="ogn_aprs";
        if(udp){
            if(!listening_&&now>=next_){
                listening_=udp_.begin(static_cast<uint16_t>(std::stoul(settings.receiver)))!=0;
                next_=now+3000;
            }
            status.receiver=listening_?OgnConnection::connecting:OgnConnection::error;
            status.receiver_error=listening_?"":"Cannot listen on the FLARM UDP port";
            for(unsigned n=0;listening_&&n<4;++n){
                const auto length=udp_.parsePacket();
                if(length<=0)break;
                std::array<uint8_t,1024> bytes{};
                if(length>int(bytes.size())){udp_.clear();++status.parser_errors;continue;}
                const auto read=udp_.read(bytes.data(),length);
                // Datagram boundaries may separate batches; never join partial
                // sentences from different senders or datagrams.
                lines_.clear();
                for(int i=0;i<read;++i)consume(bytes[i],request,aprs,directory,status);
                if(read>0&&bytes[read-1]!='\n')consume('\n',request,aprs,directory,status);
                if(read>0)last_wire_=now;
            }
            if(last_wire_&&now-last_wire_<connection_idle)status.receiver=OgnConnection::connected;
            return;
        }
        if(tcp_.connected()&&now-last_wire_>=connection_idle){tcp_.stop();lines_.clear();}
        if(!tcp_.connected()&&now>=next_){
            lines_.clear();
            traffic_={};
            const auto colon=settings.receiver.find(':');
            const auto host=settings.receiver.substr(0,colon);
            const auto port=static_cast<uint16_t>(std::stoul(settings.receiver.substr(colon+1)));
            if(tcp_.connect(host.c_str(),port,2000)){
                last_wire_=now_ms();
                failures_=0;
                next_=last_wire_+1000;
            }else next_=now_ms()+ogn_retry_delay(failures_++,esp_random());
        }
        status.receiver=tcp_.connected()?OgnConnection::connected:OgnConnection::error;
        status.receiver_error=tcp_.connected()?(ogn_aprs&&!directory?"OGN directory unavailable":""):"Local FLARM receiver unavailable";
        for(unsigned n=0;n<3072&&tcp_.available()>0;++n){
            const auto byte=tcp_.read();
            if(byte<0)break;
            last_wire_=now_ms();
            consume(static_cast<char>(byte),request,aprs,directory,status);
        }
    }
private:
    void consume(char byte,const Request& request,OgnTracks& aprs,const OgnDirectory* directory,OgnStatus& status){
        const auto result=lines_.push(byte);
        if(result==OgnLines::Result::overflow){++status.parser_errors;return;}
        if(result!=OgnLines::Result::line)return;
        const auto at=now_ms();
        if(request.settings.protocol!="ogn_aprs"){traffic_.nmea(lines_.line(),at);return;}
        OgnPacket packet;
        const auto utc=std::time(nullptr);
        const auto parsed=parse_ogn(lines_.line(),utc,packet);
        if(parsed==OgnParse::invalid)++status.parser_errors;
        if(parsed!=OgnParse::position)return;
        status.last_position=at;
        packet.sources=traffic_local_flarm;
        if(directory)aprs.ingest(packet,*directory,*request.home,request.settings,at,utc);
    }
    NetworkClient tcp_;
    NetworkUDP udp_;
    HttpsTransport http_;
    OgnLines lines_;
    FlarmTraffic traffic_;
    Millis next_=0,last_wire_=0;
    unsigned failures_=0;
    bool listening_=false;
};

void worker(void*){
    std::shared_ptr<const OgnDirectory> directory;
    auto* tracks=new(std::nothrow) OgnTracks;
    NetworkClient socket;
    OgnLines lines;
    LocalReceiver local;
    OgnStatus status;
    unsigned revision=0,failures=0;
    Millis next_connect=0,next_directory=0,last_wire=0,connected_at=0,next_publish=0;
    for(;;){
        const auto wanted=read_request();
        const auto now=now_ms();
        if(!tracks){
            status.connection=OgnConnection::error;
            status.error="OGN memory unavailable";
            publish(wanted.revision,status,{});
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }
        if(wanted.revision!=revision){
            revision=wanted.revision;
            socket.stop();lines.clear();tracks->clear();local.reset();
            next_connect=next_publish=0;failures=0;
            status.last_position.reset();status.error="";
            status.connection=wanted.settings.enabled?OgnConnection::disconnected:OgnConnection::disabled;
        }
        const auto utc=std::time(nullptr);
        if(!wanted.settings.enabled||!wanted.online||!wanted.home){
            socket.stop();tracks->clear();local.reset();
            status.active=0;
            status.connection=wanted.settings.enabled?OgnConnection::disconnected:OgnConnection::disabled;
            status.receiver=status.connection;
            publish(revision,status,{});
            vTaskDelay(pdMS_TO_TICKS(300));
            continue;
        }
        if(status.directory_ready&&status.directory_updated&&now-*status.directory_updated>=ogn_directory_lifetime){
            status.directory_ready=false;tracks->clear();
            publish(revision,status,{});
        }
        const bool external=wanted.settings.source!="only"&&utc>=1704067200;
        const bool needs_directory=external||(wanted.settings.source!="external"&&wanted.settings.protocol=="ogn_aprs"&&utc>=1704067200);
        // The TLS allocator uses PSRAM. Requiring a 48 KiB contiguous block
        // of internal RAM prevented even the first attempt on some devices.
        if(needs_directory&&now>=next_directory){
            if(auto downloaded=download_directory(revision,status.directory_error)){
                directory=std::move(downloaded);
                xSemaphoreTake(lock,portMAX_DELAY);
                directory_snapshot=directory;
                published.reset();
                xSemaphoreGive(lock);
                status.directory_updated=now_ms();status.directory_ready=true;
                tracks->clear();
                status.active=0;
                next_directory=now_ms()+refresh_interval;
            }else{
                next_directory=now_ms()+(status.directory_ready?refresh_retry:30000);
            }
            if(status.directory_updated&&now_ms()-*status.directory_updated>=ogn_directory_lifetime){
                status.directory_ready=false;
                tracks->clear();
            }
            publish(revision,status,{});
        }
        local.poll(wanted,*tracks,status.directory_ready?directory.get():nullptr,status,now_ms());
        if(read_request().revision!=revision)continue;
        if(!external){
            socket.stop();
            status.connection=OgnConnection::disabled;
            status.error="";
        }
        const auto current=now_ms();
        const auto fail=[&](const char* reason){
            socket.stop();lines.clear();
            status.error=reason;status.connection=OgnConnection::error;
            next_connect=current+ogn_retry_delay(failures++,esp_random());
        };
        if(external&&!socket.connected()){
            if(status.connection==OgnConnection::connected||status.connection==OgnConnection::connecting)fail("APRS connection closed");
            if(current>=next_connect){
                status.connection=OgnConnection::connecting;
                publish(revision,status,{});
                if(connected_at||failures)++status.reconnects;
                socket.setTimeout(3);
                const auto login=ogn_login(*wanted.home,wanted.settings.radius);
                if(!socket.connect("aprs.glidernet.org",14580,3500)||
                   socket.write(reinterpret_cast<const uint8_t*>(login.data()),login.size())!=login.size()){
                    fail("APRS connection failed");
                }else{
                    last_wire=connected_at=now_ms();
                    lines.clear();
                }
            }
        }
        for(unsigned n=0;n<3072&&socket.available()>0;++n){
            const int byte=socket.read();
            if(byte<0)break;
            last_wire=now_ms();
            const auto result=lines.push(static_cast<char>(byte));
            if(result==OgnLines::Result::overflow){++status.parser_errors;continue;}
            if(result!=OgnLines::Result::line)continue;
            const auto line=lines.line();
            if(status.connection==OgnConnection::connecting){
                if(ogn_login_accepted(line)){
                    status.connection=OgnConnection::connected;
                    status.error="";
                    failures=0;
                }
                continue;
            }
            OgnPacket packet;
            const auto at=std::time(nullptr);
            const auto parsed=parse_ogn(line,at,packet);
            if(parsed==OgnParse::invalid)++status.parser_errors;
            if(parsed==OgnParse::position){
                status.last_position=last_wire;
                if(status.directory_ready&&directory)tracks->ingest(packet,*directory,*wanted.home,wanted.settings,last_wire,at);
            }
        }
        const auto after=now_ms();
        if(status.connection==OgnConnection::connecting&&after-connected_at>12000)fail("APRS login timeout");
        if(status.connection==OgnConnection::connected&&after-last_wire>connection_idle)fail("APRS stream timeout");
        if(after>=next_publish){
            next_publish=after+750;
            auto data=std::make_shared<std::vector<Aircraft>>(needs_directory&&status.directory_ready&&directory?tracks->snapshot(*directory,after):std::vector<Aircraft>{});
            auto local_traffic=local.snapshot(after);
            local_traffic.erase(std::remove_if(local_traffic.begin(),local_traffic.end(),[&](const auto& a){
                const bool glider=a.ogn_category==1||a.ogn_category==2||a.ogn_category==6||a.ogn_category==7;
                return distance_km(*wanted.home,*a.position)>wanted.settings.radius||(glider?!wanted.settings.gliders:!wanted.settings.other);
            }),local_traffic.end());
            for(auto& contact:local_traffic){
                if(!status.last_position||contact.observed_at>status.last_position)status.last_position=contact.observed_at;
                if(utc>=1704067200)contact.ogn_position_utc=std::time(nullptr)-static_cast<std::int64_t>((after-*contact.observed_at)/1000);
            }
            combine_flarm(*data,std::move(local_traffic));
            status.active=data->size();
            publish(revision,status,std::move(data));
        }
        vTaskDelay(pdMS_TO_TICKS(60));
    }
}
}
void configure_ogn(const OgnSettings& settings,std::optional<Position> home,bool online){
    if(!settings.enabled&&!lock)return;
    if(!lock)lock=xSemaphoreCreateMutex();
    if(!lock)return;
    xSemaphoreTake(lock,portMAX_DELAY);
    if(!(request.settings==settings)||!same_home(request.home,home)||request.online!=online){
        request={settings,home,online,request.revision+1};
        published.reset();
        health.active=0;
        health.connection=settings.enabled?OgnConnection::disconnected:OgnConnection::disabled;
        health.receiver=settings.enabled&&settings.source!="external"?OgnConnection::disconnected:OgnConnection::disabled;
        health.receiver_error="";
    }
    xSemaphoreGive(lock);
    if(settings.enabled&&!task&&xTaskCreate(worker,"planeslate-ogn",16384,nullptr,1,&task)!=pdPASS){
        xSemaphoreTake(lock,portMAX_DELAY);
        health.connection=OgnConnection::error;health.error="OGN task unavailable";
        xSemaphoreGive(lock);
    }
}
std::shared_ptr<const std::vector<Aircraft>> read_ogn(const OgnSettings& settings,std::optional<Position> home){
    if(!lock||!settings.enabled)return {};
    xSemaphoreTake(lock,portMAX_DELAY);
    auto out=request.settings==settings&&same_home(request.home,home)?published:nullptr;
    const bool expired=health.directory_updated&&now_ms()-*health.directory_updated>=ogn_directory_lifetime;
    xSemaphoreGive(lock);
    if(expired&&out){
        if(settings.source=="external"||settings.protocol=="ogn_aprs")return {};
        auto local=std::make_shared<std::vector<Aircraft>>();
        for(const auto& contact:*out)if(!(contact.traffic_sources&traffic_ogn))local->push_back(contact);
        return local;
    }
    return out;
}
std::optional<Aircraft> ogn_day_identity(std::string_view key){
    if(!lock)return {};
    xSemaphoreTake(lock,portMAX_DELAY);
    const auto directory=request.settings.enabled&&health.directory_ready&&health.directory_updated&&
        now_ms()-*health.directory_updated<ogn_directory_lifetime?directory_snapshot:nullptr;
    xSemaphoreGive(lock);
    if(!directory)return {};
    const auto* entry=directory->find(ogn_directory_key(key));
    if(!entry||!entry->identifiable())return {};
    Aircraft result;
    directory->identify(*entry,result);
    if(key.substr(0,8)=="ogn-icao")result.ogn_verified_icao=key.substr(key.size()-6);
    return result;
}
OgnStatus ogn_status(){
    if(!lock)return {};
    xSemaphoreTake(lock,portMAX_DELAY);
    auto out=health;
    xSemaphoreGive(lock);
    return out;
}
}
