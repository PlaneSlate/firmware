#include "esp_usb_sd.hpp"
#include "planeslate/usb_content.hpp"
#include "planeslate/usb_serial_input.hpp"
#include "planeslate/private_livery.hpp"
#include "planeslate/reference_mappings.hpp"
#include "product.hpp"
#if defined(PLANESLATE_PLUS)
#include "esp_storage.hpp"
#include "planeslate/sd_recovery.hpp"
#include "planeslate/tail_import.hpp"
#endif
#include <Arduino.h>
#include <algorithm>
#include <atomic>
#include <ArduinoJson.h>
#include <esp_timer.h>
#include <esp_random.h>
#include <mutex>
#include <cstdio>
namespace planeslate::esp {
namespace {
std::atomic<bool> pending{false},active{false};
std::mutex submission_lock;
std::atomic<bool> local_pending{false},local_done{false},local_session{false};
std::atomic<bool> local_private{false};
std::string local_request,local_reply,local_token;
std::string request;
// One request at a time. Release/acquire hands ownership from USB to the sole SD worker.
std::atomic<bool> setup_pending{false};
std::atomic<unsigned> console_pending{0};
std::string setup_request;
TaskHandle_t input_task=nullptr;
std::atomic<TaskHandle_t> sd_task{nullptr};
void receive_frame(const std::string& wire){
    // Filter out bulk payload text: routing must not allocate a second 8 KiB JSON string.
    JsonDocument filter,header;filter["op"]=true;filter["id"]=true;
    const bool parsed=!deserializeJson(header,wire,DeserializationOption::Filter(filter));
    const auto op=header["op"].as<std::string>();
    if(parsed&&(op=="setup"||op=="preferences")){
        if(!setup_pending.load(std::memory_order_acquire)){
            setup_request=wire;setup_pending.store(true,std::memory_order_release);return;
        }
    }else if(submit_usb_sd(wire))return;
    Serial.printf("\n@PS1 {\"id\":%u,\"ok\":false,\"error\":\"Another USB request is still running\"}\n",header["id"]|0u);
}
void receive_input(void*){
    UsbSerialInput input;char buffer[512];
    for(;;){
        input.expire(static_cast<Millis>(esp_timer_get_time()/1000));
        unsigned consumed=0;
        while(Serial.available()&&consumed<16384){
            const auto count=Serial.readBytes(buffer,std::min<std::size_t>(sizeof(buffer),Serial.available()));
            if(!count)break;
            consumed+=count;
            const auto now=static_cast<Millis>(esp_timer_get_time()/1000);
            for(std::size_t i=0;i<count;++i)input.feed(buffer[i],now,receive_frame,
                [](char value){console_pending.fetch_or(value=='n'?1u:2u,std::memory_order_release);});
        }
        vTaskDelay(1);
    }
}
UsbContent manager("/sdcard",product.id);
PrivateLiveryImport private_liveries("/sdcard",[](const std::string& type){return type_mapping(reference::mappings,type)!=nullptr;});
#if defined(PLANESLATE_PLUS)
TailImport tails("/sdcard");
#endif
portMUX_TYPE progress_lock=portMUX_INITIALIZER_UNLOCKED;
TransferProgress progress;
Millis progress_at=0,last_event=0;
unsigned request_id=0;
bool progress_ready=false;
const char* phase_name(TransferPhase phase){const char* names[]={"idle","receiving","verifying","activating","complete","failed","cancelled"};return names[static_cast<unsigned>(phase)];}
void changed_progress(const TransferProgress& value){
    const auto now=static_cast<Millis>(esp_timer_get_time()/1000);
    portENTER_CRITICAL(&progress_lock);progress=value;progress_at=now;progress_ready=true;portEXIT_CRITICAL(&progress_lock);
    if(manager.events()&&(now-last_event>=500||value.phase==TransferPhase::complete||value.phase==TransferPhase::failed)){
        last_event=now;Serial.printf("\n@PS1 {\"id\":%u,\"ok\":true,\"progress\":true,\"phase\":\"%s\",\"received\":%u,\"total\":%u,\"checked\":%u,\"files\":%u}\n",request_id,phase_name(value.phase),static_cast<unsigned>(value.received),static_cast<unsigned>(value.total),value.checked,value.files);
    }
}
}
bool start_usb_input(){return input_task||xTaskCreate(receive_input,"planeslate-usb",4096,nullptr,2,&input_task)==pdPASS;}
bool take_usb_setup(std::string& wire){
    if(!setup_pending.load(std::memory_order_acquire))return false;
    wire=std::move(setup_request);setup_pending.store(false,std::memory_order_release);return true;
}
unsigned take_usb_console(){return console_pending.exchange(0,std::memory_order_acquire);}
bool submit_usb_sd(const std::string& wire){
    std::lock_guard<std::mutex> guard(submission_lock);
    if(local_pending.load(std::memory_order_acquire)||local_session.load(std::memory_order_acquire))return false;
    if(pending.load(std::memory_order_acquire)||wire.size()>10000)return false;
    request=wire;pending.store(true,std::memory_order_release);
    if(auto task=sd_task.load(std::memory_order_acquire))xTaskNotifyGive(task);
    return true;
}
void wait_usb_sd(Millis timeout){ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(timeout));}
SetupResponse local_sd_upload(const std::string& wire,bool private_upload){
    JsonDocument input;if(wire.size()>8192||deserializeJson(input,wire))return {400,"{\"error\":\"Invalid local upload\"}"};
    const auto op=input["op"].as<std::string>();
    if(op!="upload-start"&&op!="upload-chunk"&&op!="upload-finish"&&op!="upload-abort")return {400,"{\"error\":\"Invalid upload action\"}"};
    {
        std::lock_guard<std::mutex> guard(submission_lock);
        if(local_pending.load()||pending.load()||(!local_session.load()&&active.load()))return {409,"{\"error\":\"Another SD operation is running\"}"};
        if(op=="upload-start"){
            if(local_session.load())return {409,"{\"error\":\"Another upload is running\"}"};
            local_private.store(private_upload);
            char token[25];std::snprintf(token,sizeof(token),"%08x%08x%08x",unsigned(esp_random()),unsigned(esp_random()),unsigned(esp_random()));local_token=token;
        }else if(!local_session.load()||local_private.load()!=private_upload||input["session"].as<std::string>()!=local_token)return {409,"{\"error\":\"Upload session expired\"}"};
        JsonDocument request;request["id"]=0;
        if(op=="upload-start"){request["op"]="content-start";request["bytes"]=input["bytes"];request["sha256"]=input["sha256"];}
        if(op=="upload-chunk"){request["op"]="content-chunk";request["offset"]=input["offset"];request["hex"]=input["hex"];}
        if(op=="upload-finish")request["op"]="content-finish";
        if(op=="upload-abort")request["op"]="abort";
        if(private_upload){
            request["op"]=op=="upload-start"?"private-start":op=="upload-chunk"?"private-chunk":op=="upload-finish"?"private-finish":"private-abort";
            if(op=="upload-start")for(const char* key:{"type","registration","width","height","replace"})request[key]=input[key];
        }
        local_request.clear();serializeJson(request,local_request);local_done.store(false);local_pending.store(true,std::memory_order_release);
    }
    if(auto task=sd_task.load(std::memory_order_acquire))xTaskNotifyGive(task);
    const auto started=millis();while(!local_done.load(std::memory_order_acquire)){
        if(millis()-started>90000)return {504,"{\"error\":\"Upload request timed out; previous content remains active until verified\"}"};vTaskDelay(pdMS_TO_TICKS(10));
    }
    JsonDocument result;if(deserializeJson(result,local_reply)||result["ok"]!=true)return {409,local_reply};
    if(op=="upload-start")result["session"]=local_token;
    std::string reply;serializeJson(result,reply);return {200,reply};
}
SetupResponse local_content_upload(const std::string& wire){return local_sd_upload(wire,false);}
SetupResponse local_livery_upload(const std::string& wire){return local_sd_upload(wire,true);}
bool tick_usb_sd(Millis now,bool mounted){
    static bool initialized=false;if(!initialized){manager.progress(changed_progress);sd_task.store(xTaskGetCurrentTaskHandle(),std::memory_order_release);initialized=true;}
    manager.tick(now,mounted);
    private_liveries.tick(now,mounted);
    if(local_session.load()&&!(local_private.load()?private_liveries.active():manager.active()))local_session.store(false);
    if(local_pending.load(std::memory_order_acquire)){
#if defined(PLANESLATE_PLUS)
        if(tails.active())local_reply="{\"ok\":false,\"error\":\"Tail import active\"}";
        else
#endif
        local_reply=local_private.load()?private_liveries.command(local_request,now,mounted):manager.command(local_request,now,mounted);
        const bool busy=manager.active()||private_liveries.active();
        local_session.store(busy,std::memory_order_release);active.store(busy);local_pending.store(false,std::memory_order_release);local_done.store(true,std::memory_order_release);return busy;
    }
#if defined(PLANESLATE_PLUS)
    tails.tick(now,mounted);
#endif
    if(pending.load(std::memory_order_acquire)){
        JsonDocument input,filter;filter["id"]=true;filter["op"]=true;
        if(!deserializeJson(input,request,DeserializationOption::Filter(filter)))request_id=input["id"]|0u;
#if defined(PLANESLATE_PLUS)
        const auto operation=input["op"].as<std::string>();
        if(operation=="tail-baud"){
            JsonDocument baud_request;const bool parsed=!deserializeJson(baud_request,request);const unsigned baud=baud_request["baud"]|0u;
            const bool allowed=parsed&&baud_request.size()==3&&(baud==115200||baud==230400||baud==460800||baud==921600||baud==1500000)&&!manager.active()&&!tails.active();
            pending.store(false,std::memory_order_release);Serial.printf("\n@PS1 {\"id\":%u,\"ok\":%s}\n",request_id,allowed?"true":"false");Serial.flush();if(allowed)Serial.updateBaudRate(baud);return false;
        }
        if(operation.compare(0,5,"tail-")==0){
            const auto reply=manager.active()?std::string("{\"ok\":false,\"error\":\"Content update active\"}"):tails.command(request,now,mounted);
            pending.store(false,std::memory_order_release);active.store(tails.active());Serial.printf("\n@PS1 %s\n",reply.c_str());return tails.active();
        }
        if(tails.active()){pending.store(false,std::memory_order_release);Serial.printf("\n@PS1 {\"id\":%u,\"ok\":false,\"error\":\"Tail import active\"}\n",request_id);return true;}
        if(input["op"]=="format-sd"){
            const bool allowed=authorized_plus_sd_format(request)&&mounted&&!manager.active();
            const bool ok=allowed&&format_plus_sd_for_recovery();
            pending.store(false,std::memory_order_release);
            Serial.printf("\n@PS1 {\"id\":%u,\"ok\":%s,\"formatted\":%s,\"message\":\"%s\"}\n",request_id,ok?"true":"false",ok?"true":"false",ok?"External SD formatted; restarting with settings retained":"SD format rejected or failed");
            if(allowed){Serial.flush();vTaskDelay(pdMS_TO_TICKS(200));ESP.restart();}
            return false;
        }
#endif
        auto reply=manager.command(request,now,mounted);
        if(input["op"]=="info"){
            JsonDocument info;
            if(!deserializeJson(info,reply)&&info["ok"]==true){
                info["usb_setup_protocol"]=1;
                info["usb_receive_task"]=input_task!=nullptr;
                if(input_task)info["usb_receive_stack_free"]=uxTaskGetStackHighWaterMark(input_task);
                reply.clear();serializeJson(info,reply);
            }
        }
        // Each response is a single serial write, distinct from ordinary firmware logs.
        pending.store(false,std::memory_order_release);
        Serial.printf("\n@PS1 %s\n",reply.c_str());
    }
    const bool busy=manager.active()||private_liveries.active()
#if defined(PLANESLATE_PLUS)
        ||tails.active()
#endif
        ;active.store(busy);return busy;
}
bool usb_sd_active(){return active.load()||pending.load(std::memory_order_acquire)||local_pending.load(std::memory_order_acquire)||local_session.load(std::memory_order_acquire);}
bool usb_sd_progress(TransferProgress& out,Millis now){portENTER_CRITICAL(&progress_lock);out=progress;const auto at=progress_at;const bool ready=progress_ready;portEXIT_CRITICAL(&progress_lock);return ready&&(usb_sd_active()||(now>=at&&now-at<4000));}
bool usb_sd_changed(){return manager.changed();}
bool usb_private_livery_changed(){return private_liveries.changed();}
bool usb_tail_changed(){
#if defined(PLANESLATE_PLUS)
    return tails.changed();
#else
    return false;
#endif
}
}
