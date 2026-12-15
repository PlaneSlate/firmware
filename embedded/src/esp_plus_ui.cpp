#if defined(PLANESLATE_PLUS)
#include "planeslate/device_settings.hpp"
#include "esp_ui.hpp"
#include "planeslate/sky_view.hpp"
#include "esp_board.hpp"
#include "esp_live.hpp"
#include "esp_setup.hpp"
#include "esp_usb_sd.hpp"
#include "esp_livery_update.hpp"
#include "esp_firmware_update.hpp"
#include "esp_firmware_notice.hpp"
#include "product.hpp"
#include "planeslate/plus_ui.hpp"
#include "planeslate/display_frame.hpp"
#include <Arduino.h>
#include <mutex>
#include <freertos/queue.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <algorithm>
#include <cmath>
namespace planeslate::esp {
namespace {
std::uint16_t* pixels=nullptr;
std::uint16_t* auxiliary=nullptr;
bool ready=false,touch_ready=false,setup_page=false,location_setup=false,entering=false,consume=false,tracking_near=false;
bool mode_picker=false;
ui::Gestures gestures;
ui::ClockAnimation clock_animation;
MapGestures spatial_gestures;
bool spatial_was_active=false,spatial_navigation=false,raw_pressed=false;
int contact_y=0,contact_x=0,list_y=0,list_movement=0;bool list_drag=false,list_contact=false;
std::optional<PositionedAircraft> browser_selected;
std::optional<Millis> browser_contact;
bool browser_snapshot_pending=false;
ui::PlusControls controls;
MapExploration exploration;
ui::RadarMotion radar_motion;
NightMode night;
LiveSnapshot data;
std::optional<Airport> airport_details;
std::shared_ptr<const Airport> weather_airport;
std::string airport_runway,airport_runway_id;
std::optional<RouteOverviewSnapshot> route_details;
ui::PlusDetailState aircraft_detail;
std::optional<ui::PlusAirlineTarget> presented_airline;
std::optional<Aircraft> pressed_airline;
unsigned airport_page=0;
unsigned airport_traffic_offset=0;
std::string airport_selected_icao24;
bool airport_mode_overview=false,airport_board_arrivals=true;
unsigned presented_airport_page=0,pressed_airport_page=0;
struct AirportMapTouchFrame {
    std::string airport_id,selected_icao24;
    std::shared_ptr<const AirportTraffic> traffic;
    std::shared_ptr<const AirportMap> chart;
    std::shared_ptr<const MapFrame> basemap;
    Millis now=0;
    unsigned offset=0;
};
AirportMapTouchFrame presented_airport_map,pressed_airport_map;
QueueHandle_t touch_samples=nullptr;
TaskHandle_t touch_sampler=nullptr;
void collect_touch(void*){
    for(;;){
        if(auto sample=board_touch().read()){
            if(xQueueSend(touch_samples,&*sample,0)!=pdTRUE){ports::TouchSample discarded{};xQueueReceive(touch_samples,&discarded,0);xQueueSend(touch_samples,&*sample,0);}
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
UiHealth metrics,published_health;
std::mutex health_mutex;
void publish_health(){std::lock_guard<std::mutex> guard(health_mutex);published_health=metrics;}
Millis next_touch=0,next_frame=0,next_snapshot=0;
unsigned frame_sequence=0,frame_at=0,rotation=0,previous_page=99,candidate=0;
std::uint64_t total_us=0;
std::string flight_entry,notice;
void choose_page(Navigation& nav,unsigned page,Millis now){nav.close_menu(now);nav.page=page;nav.touch_activity(now);}
void record(unsigned started,bool success){metrics.last_us=micros()-started;total_us+=metrics.last_us;++metrics.count;metrics.mean_us=total_us/metrics.count;if(!success)++metrics.errors;}
}
const MapExploration& map_exploration(){return exploration;}
std::string selected_airport_id(){return airport_details?airport_details->id:std::string{};}
UiHealth ui_health(){std::lock_guard<std::mutex> guard(health_mutex);auto result=published_health;result.display=ready;result.touch=touch_ready;return result;}
unsigned aircraft_detail_kind(){if(!aircraft_detail.active())return 0;const auto kind=aircraft_detail.kind==ui::DetailKind::qr||aircraft_detail.kind==ui::DetailKind::sources||aircraft_detail.kind==ui::DetailKind::description?aircraft_detail.parent:aircraft_detail.kind;return unsigned(kind);}
std::uint8_t* capture_display(std::size_t& bytes){
    bytes=0;if(!ready||!frame_sequence)return nullptr;
    const auto size=ui::display_frame_bytes(1280,720);
    auto* image=static_cast<std::uint8_t*>(heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(!image)return nullptr;
    if(!ui::encode_display_frame(image,size,pixels,1280,frame_sequence,frame_at,rotation,720)){heap_caps_free(image);return nullptr;}
    bytes=size;return image;
}
bool start_ui(){
    Serial.printf("[plus-display] initialize; psram_free=%u\n",unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
    start_board_io();ready=board_display().initialize();touch_ready=start_board_touch();
    Serial.printf("[plus-display] panel=%u touch=%u status=%s\n",ready,touch_ready,display_status().c_str());
    if(!ready)return false;
    if(touch_ready){
        touch_samples=xQueueCreate(256,sizeof(ports::TouchSample));
        if(touch_samples&&xTaskCreatePinnedToCore(collect_touch,"plus-touch",4096,nullptr,2,&touch_sampler,0)!=pdPASS){vQueueDelete(touch_samples);touch_samples=nullptr;}
    }
    pixels=static_cast<std::uint16_t*>(heap_caps_malloc(1280*720*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    auxiliary=static_cast<std::uint16_t*>(heap_caps_malloc(1280*720*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(!pixels||!auxiliary){if(pixels)heap_caps_free(pixels);if(auxiliary)heap_caps_free(auxiliary);pixels=auxiliary=nullptr;ready=false;board_display().sleep(true);}
    if(ready){
        ui::Canvas canvas(pixels,1280,720);canvas.clear(ui::background);
        canvas.text(640,220,"PlaneSlate Plus",3,ui::accent,1150);
        canvas.text(640,330,"Starting local display...",1,ui::white,1150);
        board_display().brightness(80);board_display().sleep(false);
        ready=board_display().flush(0,0,1280,720,pixels);
        Serial.printf("[plus-display] first_frame=%u; psram_free=%u\n",ready,unsigned(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)));
    }
    return ready;
}
void tick_ui(Settings& settings,SettingsStore& store,Navigation& nav,Millis now){
    if(!ready)return;
    const auto landscape_rotation=settings.screen_rotation==180?180u:0u;
    const auto old_page=previous_page;bool dirty=controls.tick(now)||nav.page!=previous_page;previous_page=nav.page;
    if(nav.page!=4)controls.weather_location_details=false;
    if(nav.page==2&&old_page!=2)nav.statistics=StatsPage::now;
    controls.browser.main_sort=settings.nearby_sort=="altitude"?NearbySort::altitude:settings.nearby_sort=="speed"?NearbySort::speed:NearbySort::distance;
    if(nav.page==7){nav.page=2;controls.browser={};}
    if(nav.page==6){nav.page=2;controls.browser.open(ui::StatisticsScreen::nearby,data);}
    if(old_page==6&&nav.page!=6&&controls.browser.main&&controls.browser.screen==ui::StatisticsScreen::nearby)controls.browser.screen=ui::StatisticsScreen::none;
    static ui::SkyInteraction sky_interaction;static unsigned sky_previous_page=99;
    if(nav.page==5&&sky_previous_page!=5){controls.sky_centre=settings.sky_bearing;sky_interaction={};dirty=true;}sky_previous_page=nav.page;
    if(controls.sky_default!=settings.sky_bearing){controls.sky_centre=settings.sky_bearing;controls.sky_default=settings.sky_bearing;dirty=true;}
    if(now>=next_snapshot){next_snapshot=now+500;LiveSnapshot latest;if(read_live_snapshot(latest)){
        const bool filter_changed=!(latest.applied_altitude_filter==data.applied_altitude_filter);
        const bool filtered_population_changed=latest.applied_altitude_filter.enabled&&
            (latest.traffic.population.size()!=data.traffic.population.size()||
             latest.radar_population.size()!=data.radar_population.size());
        if(filter_changed||filtered_population_changed){dirty=true;browser_snapshot_pending=true;}
        dirty|=latest.traffic.last_success!=data.traffic.last_success||latest.traffic_status!=data.traffic_status||latest.selected_icao24!=data.selected_icao24||latest.image!=data.image||latest.radar_map!=data.radar_map||latest.rain_radar!=data.rain_radar||latest.tracking.map!=data.tracking.map||latest.weather!=data.weather||latest.history!=data.history||latest.route_overview.map!=data.route_overview.map;
        dirty|=latest.airport_map!=data.airport_map||latest.airport_traffic!=data.airport_traffic||latest.airport_basemap!=data.airport_basemap||
            latest.mode_airport!=data.mode_airport||latest.mode_airport_checked!=data.mode_airport_checked||latest.airport_movements!=data.airport_movements||
            latest.airport_aircraft_details!=data.airport_aircraft_details||latest.airport_logo!=data.airport_logo;
        dirty|=nav.mode==Mode::tracking&&(latest.tracking.record.state!=data.tracking.record.state||
            latest.tracking.record.last_contact!=data.tracking.record.last_contact||latest.tracking.status!=data.tracking.status||
            latest.tracking.record.candidates.size()!=data.tracking.record.candidates.size()||latest.tracking.image!=data.tracking.image||
            latest.tracking.destination!=data.tracking.destination);
        dirty|=latest.detail_catalog!=data.detail_catalog||latest.detail_livery!=data.detail_livery||latest.detail_neutral!=data.detail_neutral||latest.detail_logo!=data.detail_logo||latest.detail_map!=data.detail_map;
        dirty|=latest.statistics_assets_revision!=data.statistics_assets_revision;
        dirty|=latest.statistics_assets.size()!=data.statistics_assets.size();
        if(latest.statistics_assets.size()==data.statistics_assets.size())for(unsigned i=0;i<latest.statistics_assets.size();++i)dirty|=latest.statistics_assets[i].image!=data.statistics_assets[i].image;
        data=std::move(latest);
        }}
    const bool needs_setup=setup_page||settings.ssid.empty()||!settings.location;
    static ui::DeviceSettingsMenu device_menu;
    static FirmwarePrompt firmware_prompt;
    static bool firmware_presented=false;
    const ui::DeviceSettingsPort settings_port{
        [](){auto r=device_settings_status();return ui::DeviceSettingsReply{r.status,std::move(r.body)};},
        [now](const std::string& path,const std::string& body){auto r=device_settings_action(path,body,now);return ui::DeviceSettingsReply{r.status,std::move(r.body)};},
        [&]{return firmware_prompt.open(settings.language=="de",true);}};

    const auto epoch=std::time(nullptr);static std::time_t last_epoch=0;static std::string last_zone;static std::optional<std::tm> local_time;
    if(epoch!=last_epoch||last_zone!=settings.timezone_name){std::tm local{};local_time=local_device_time(settings.timezone_name,epoch,local)?std::optional<std::tm>{local}:std::nullopt;last_epoch=epoch;last_zone=settings.timezone_name;}
    auto night_settings=settings.night;if(needs_setup||entering||device_menu.active())night_settings.enabled=false;
    const auto old_night=night.behavior();nav.configure_night(night.update(night_settings,local_time,now),now);dirty|=old_night!=night.behavior();
    static Mode applied=Mode::local;static std::string applied_flight;
    if(settings.mode!=applied||settings.tracking_flight!=applied_flight){
        airport_mode_overview=false;airport_board_arrivals=true;airport_traffic_offset=0;airport_selected_icao24.clear();
        presented_airport_page=pressed_airport_page=0;
        presented_airport_map=pressed_airport_map={};
        if(settings.mode==Mode::tracking&&!settings.tracking_flight.empty()){
            if(request_tracking(settings.tracking_flight,data.tracking)){
                nav.change_mode(Mode::tracking,now);entering=false;candidate=0;tracking_near=false;notice.clear();
                aircraft_detail={};airport_details.reset();controls.browser={};controls.menu=false;controls.range_menu=false;controls.held=false;
                if(route_details){route_details.reset();close_route_overview();}
            }
        }
        else if(nav.mode!=Mode::local){stop_tracking();nav.change_mode(Mode::local,now);}
        applied=settings.mode;applied_flight=settings.tracking_flight;dirty=true;
    }
    const auto mode_airport=nav.mode==Mode::airport&&data.mode_airport_code==settings.airport_mode_code?data.mode_airport:nullptr;
    nav.configure_clock(nav.mode==Mode::airport?settings.airport_screen_enabled[3]:nav.mode==Mode::local&&settings.clock_enabled,settings.clock_duration,nav.mode==Mode::local&&settings.clock_permanent,now);
    if(device_menu.active())nav.menu_open=true;
    dirty|=device_menu.tick(now,settings_port);
    firmware_prompt.allow_automatic(settings.auto_firmware_checks);
    if(firmware_presented&&!firmware_prompt.active())dirty=true;
    if(settings.auto_firmware_checks&&!raw_pressed&&!consume&&touch_ready&&!nav.display_sleeping()&&!nav.night_clock()&&
       !needs_setup&&!entering&&!nav.menu_open&&!controls.menu&&!controls.range_menu&&!mode_picker&&
       !airport_details&&!route_details&&!aircraft_detail.active()&&
       (controls.browser.screen==ui::StatisticsScreen::none||controls.browser.screen==ui::StatisticsScreen::overview)){
        if(firmware_prompt.open(settings.language=="de")){
            gestures.cancel();spatial_gestures.cancel();clock_animation.painted=false;dirty=true;
        }
    }
    if(firmware_prompt.active())nav.touch_activity(now);
    dirty|=controls.clock_tick(nav.clock_active(now)&&!nav.menu_open,now);
    nav.configure_weather(nav.mode==Mode::airport?settings.airport_screen_enabled[2]:nav.mode==Mode::local&&settings.weather_enabled,settings.weather_rotate,settings.weather_screen_seconds);
    if(nav.mode==Mode::airport)nav.configure_airport(settings.airport_screen_enabled,settings.airport_screen_seconds,now);
    nav.configure_extra(5,settings.sky_enabled&&nav.mode==Mode::local,settings.sky_rotate,settings.sky_seconds);
    nav.configure_extra(6,false,false,15);
    nav.configure_extra(7,false,false,15);
    nav.configure_extra(today_over_page,nav.mode==Mode::local&&settings.today_over_enabled,true,settings.today_over_seconds);
    if(settings.location)exploration.configure(*settings.location,settings.radius,settings.map_return_seconds,now);
    dirty|=exploration.tick(now);
    aircraft_detail.refresh(data);
    auto view_now=[&]{ui::View view{settings,nav,data,now,needs_setup,notice};view.sky_center=controls.sky_centre;view.sky_interaction=&sky_interaction;view.exploration=&exploration;view.radar_motion=&radar_motion;view.setup_connected=setup_network_connected();view.detail=aircraft_detail.active()?&aircraft_detail:nullptr;view.utc=epoch;view.weather_airport=weather_airport.get();view.tracking_near=tracking_near;return view;};
    auto save=[&](Settings changed){if(store.save(changed)){settings=std::move(changed);notice.clear();dirty=true;return true;}notice="Could not save settings";return false;};
    auto select=[&](const std::string& id,unsigned page){if(id.empty())return;const auto& pop=data.radar_population.empty()?data.traffic.population:data.radar_population;nav.select_marker(id,now,pop);nav.select_marker(id,now,data.traffic.population);ui::prepare_aircraft_details(data,id,true);nav.page=page;dirty=true;};
    auto airport_map_action=[&](const Airport& airport,const ui::TouchAction& action){
        if(pressed_airport_map.airport_id!=airport.id)return false;
        const int x=action.x,y=action.y;const bool tap=action.gesture==Gesture::tap;
        const ui::AirportMapScene hit{&airport,pressed_airport_map.chart.get(),pressed_airport_map.basemap.get(),
            pressed_airport_map.traffic.get(),nav.mode,pressed_airport_map.now,pressed_airport_map.selected_icao24};
        if((tap&&x>=918&&x<1256&&y>=ui::airport_traffic_top&&y<628)||(x>=898&&(action.gesture==Gesture::up||action.gesture==Gesture::down))){
            const auto traffic=ui::airport_map_traffic(hit);
            const auto size=traffic.size();
            const unsigned step=ui::airport_traffic_page_size,last=size?unsigned(size-1)/step*step:0;
            airport_traffic_offset=std::min(airport_traffic_offset,last);
            if(const auto* selected=tap?ui::airport_map_row_hit(traffic,pressed_airport_map.offset,x,y):nullptr){
                airport_selected_icao24=selected->aircraft.icao24;return true;
            }
            if(!tap||y>=580){
                if((tap&&x>=1180)||action.gesture==Gesture::up)airport_traffic_offset=std::min(airport_traffic_offset+step,last);
                if(((tap&&x<990)||action.gesture==Gesture::down)&&airport_traffic_offset)airport_traffic_offset-=step;
            }
            return true;
        }
        if(tap&&x>=24&&x<876&&y>=74&&y<622){
            if(auto id=ui::airport_map_aircraft_hit(hit,x,y);!id.empty()){
                airport_selected_icao24=std::move(id);
                const auto traffic=ui::airport_map_traffic(hit);
                const auto selected=std::find_if(traffic.begin(),traffic.end(),[&](const auto* row){return row->aircraft.icao24==airport_selected_icao24;});
                if(selected!=traffic.end())airport_traffic_offset=unsigned(selected-traffic.begin())/ui::airport_traffic_page_size*ui::airport_traffic_page_size;
                return true;
            }
            airport_runway=ui::airport_map_runway_hit(hit,1280,720,x,y);airport_runway_id=airport.id;return true;
        }
        return false;
    };
    for(unsigned event=0;touch_ready&&event<(touch_samples?128u:1u);++event){
        if(!touch_samples&&now<next_touch)break;
        next_touch=now+20;
        std::optional<ports::TouchSample> sample;
        if(touch_samples){ports::TouchSample queued{};if(xQueueReceive(touch_samples,&queued,0)!=pdTRUE)break;sample=queued;}
        else sample=board_touch().read();
        const bool spatial=!firmware_prompt.active()&&!needs_setup&&!entering&&!nav.menu_open&&!controls.menu&&!airport_details&&!route_details&&!aircraft_detail.active()&&!nav.clock_active(now)&&!nav.display_sleeping()&&nav.mode==Mode::local&&(nav.page==1||nav.page==5);
        if(spatial!=spatial_was_active){gestures.cancel();spatial_gestures.cancel();spatial_was_active=spatial;}
        const auto event_at=sample?sample->at:now;
        if(sample){if(sample->x<0||sample->x>=1280||sample->y<0||sample->y>=720){gestures.cancel();spatial_gestures.cancel();sample.reset();}else *sample=ui::plus_orient_touch(*sample,landscape_rotation);}
        if(firmware_prompt.active()&&firmware_presented&&!nav.display_sleeping()){
            if(sample)raw_pressed=sample->pressed;
            if(const auto action=gestures.sample(sample,event_at,1280)){
                firmware_prompt.touch(1280,720,*action);dirty=true;
            }
            continue;
        }
        if(sample&&sample->pressed){if(!raw_pressed){contact_y=sample->y;contact_x=sample->x;list_y=sample->y;list_movement=0;list_drag=false;list_contact=!aircraft_detail.active()&&!nav.clock_active(now)&&controls.browser.screen>=ui::StatisticsScreen::nearby&&controls.browser.screen<=ui::StatisticsScreen::daily&&sample->y>=204&&sample->y<644;spatial_navigation=nav.page==1||contact_y<56||contact_y>=684||!settings.sky_interactive||!ui::sky_pan_hit(1280,contact_x,contact_y)||!sky_interaction.candidates.empty()||sky_interaction.upcoming_flybys;
            pressed_airline.reset();
            if(presented_airline&&presented_airline->contains(contact_x,contact_y))pressed_airline=presented_airline->aircraft;
            pressed_airport_page=presented_airport_page;
            pressed_airport_map=presented_airport_map;
        }
            if(nav.display_sleeping()){night.wake(nav,now);nav.interact(Gesture::tap,now,data.traffic.population);consume=true;dirty=true;}else nav.touch_activity(now);
        }
        const bool released=sample&&!sample->pressed&&raw_pressed;
        const bool list_was_contact=list_contact;
        if(sample&&sample->pressed&&list_contact)list_movement=std::max(list_movement,std::max(std::abs(sample->x-contact_x),std::abs(sample->y-contact_y)));
        bool consumed_list_drag=false;
        if(sample&&list_contact){
            const int dy=list_y-sample->y;
            if(sample->pressed&&std::abs(sample->y-contact_y)>12&&std::abs(sample->y-contact_y)>std::abs(sample->x-contact_x)){list_drag=true;gestures.cancel();}
            if(sample->pressed&&std::abs(dy)>=44){controls.browser.scroll(dy/44);list_y=sample->y;list_drag=true;dirty=true;gestures.cancel();}
            if(list_drag){gestures.cancel();consumed_list_drag=true;}
            if(!sample->pressed){list_contact=false;list_drag=false;}
        }
        if(sample)raw_pressed=sample->pressed;
        std::optional<ui::TouchAction> action;
        if(consumed_list_drag){gestures.cancel();}
        else if(consume){gestures.cancel();spatial_gestures.cancel();if(sample&&!sample->pressed)consume=false;}
        else if(spatial){
            if(auto event=spatial_gestures.sample(sample,event_at,1280,spatial_navigation)){
                dirty=true;nav.touch_activity(now);
                if(event->kind==MapGestureKind::drag){
                    if(nav.page==5&&settings.sky_interactive)controls.sky_centre=sky_pan(controls.sky_centre,event->dx,settings.sky_fov,1152,2);
                }else if(event->kind!=MapGestureKind::pinch){
                    action=ui::TouchAction{event->kind==MapGestureKind::left?Gesture::left:event->kind==MapGestureKind::right?Gesture::right:event->kind==MapGestureKind::up?Gesture::up:event->kind==MapGestureKind::down?Gesture::down:event->kind==MapGestureKind::long_press?Gesture::long_press:Gesture::tap,event->x,event->y};
                }
            }
        }else{
            const bool reading=aircraft_detail.kind==ui::DetailKind::squawks||aircraft_detail.kind==ui::DetailKind::description;
            action=gestures.sample(sample,event_at,1280,reading?56:0);
        }
        if(action&&list_was_contact&&action->gesture==Gesture::tap&&list_movement>12)action.reset();
        if(action){
            dirty=true;nav.touch_activity(now);controls.clock_activity(now);const bool tap=action->gesture==Gesture::tap;const auto square=ui::plus_auxiliary_point(action->x,action->y);
            if(device_menu.active()){
                if(!device_menu.touch(*action,settings_port)){
                    nav.close_menu(now);
                    if(device_menu.take_sleep())nav.sleep(now);
                }
            }
            else if(tap&&needs_setup&&ui::offline_settings_hit(true,action->x,action->y)){
                nav.menu_open=true;device_menu.open(true,settings_port);
            }
            else if(entering&&tap){
                const auto key=ui::keyboard_hit(800,square.first,square.second);
                if(key=='!'){entering=false;mode_picker=true;notice.clear();}
                else if(key=='<'){if(!flight_entry.empty())flight_entry.pop_back();notice.clear();}
                else if(key=='>'){
                    if(request_tracking(flight_entry,data.tracking)){entering=false;candidate=0;tracking_near=false;notice.clear();controls.browser={};controls.held=false;nav.change_mode(Mode::tracking,now);}
                    else notice="Enter e.g. LX2806";
                }else if(key&&flight_entry.size()<8){flight_entry+=key;notice.clear();}
            }
            else if(entering){}
            else if(setup_page){if(tap){setup_page=false;nav.close_menu(now);}}
            else if(controls.menu){
                if(tap){
                    const int target=ui::plus_screen_menu_hit(view_now(),action->x,action->y);
                    controls.menu=false;
                    if(target==ui::plus_screen_menu_settings){mode_picker=false;nav.menu_open=true;device_menu.open(true,settings_port);}
                    else if(target==ui::plus_screen_menu_hold)controls.held=!controls.held;
                    else if(target>=0){
                        if(nav.mode==Mode::local&&target==3)nav.show_clock(now);
                        else {
                            if(nav.mode==Mode::local&&nav.clock_active(now))nav.dismiss_clock(now);
                            controls.browser={};controls.range_menu=false;
                            choose_page(nav,target==6?2:unsigned(target),now);
                            if(target==6)controls.browser.open(ui::StatisticsScreen::nearby,data);
                            if(target==2&&nav.mode==Mode::local)nav.statistics=StatsPage::now;
                        }
                    }
                }else if(action->gesture==Gesture::left||action->gesture==Gesture::right)controls.menu=false;
            }
            else if(tap&&ui::plus_menu_hit(action->x,action->y)&&!needs_setup&&!nav.menu_open&&!nav.night_clock()&&
                !airport_mode_overview&&!airport_details&&!route_details&&!aircraft_detail.active()&&
                (controls.browser.screen==ui::StatisticsScreen::none||controls.browser.screen==ui::StatisticsScreen::overview))controls.reveal(now);
            else if(nav.mode==Mode::airport&&!nav.menu_open&&!nav.night_clock()&&!needs_setup){
                const int x=action->x,y=action->y;
                const auto header=ui::plus_airport_header_hit(pressed_airport_page,x,y);
                if(airport_mode_overview){
                    if((tap&&((x>=24&&x<300&&y>=626&&y<682)||(x<66&&y<60)))||action->gesture==Gesture::right)airport_mode_overview=false;
                }else if((tap||action->gesture==Gesture::long_press)&&header==ui::PlusAirportHeader::settings)
                    controls.reveal(now);
                else if(tap&&mode_airport&&header==ui::PlusAirportHeader::info){
                    if(nav.page!=1)choose_page(nav,1,now);
                    airport_mode_overview=true;
                }
                else if(const int tab=tap&&mode_airport?ui::plus_airport_board_tab_hit(pressed_airport_page,x,y):-1;tab>=0){
                    if(nav.page!=2)choose_page(nav,2,now);
                    airport_board_arrivals=tab==0;
                }
                else if(action->gesture==Gesture::left||action->gesture==Gesture::right)nav.step_airport(action->gesture==Gesture::left,now);
                else if(const auto page=tap?ui::plus_airport_rotation_hit(settings,x,y):-1;page>=0)choose_page(nav,unsigned(page),now);
                else if(mode_airport&&pressed_airport_page==1&&airport_map_action(*mode_airport,*action)&&nav.page!=1)choose_page(nav,1,now);
            }
            // The visible clock owns its input, even if a covered detail view
            // still retains state. Keep this before all underlying view handlers.
            else if(nav.clock_active(now)&&(nav.night_clock()||!nav.menu_open)){
                if(tap){
                    if(nav.night_clock())night.wake(nav,now);
                    // A touch reveals navigation; horizontal swipes still leave
                    // the clock through the established navigation path.
                }else if(action->gesture==Gesture::long_press&&!nav.night_clock())nav.interact(action->gesture,now,data.traffic.population);
                else if(ui::swipe_clock(nav,action->gesture,now,data.traffic.population)){
                    aircraft_detail={};airport_details.reset();controls.browser={};controls.menu=false;controls.range_menu=false;
                    if(route_details){route_details.reset();close_route_overview();}
                }
            }
            else if(nav.menu_open&&mode_picker){if(tap){
                const int hit=ui::plus_mode_hit(action->x,action->y);
                if(hit==0){mode_picker=false;if(nav.mode==Mode::tracking)stop_tracking();if(nav.mode!=Mode::local)nav.change_mode(Mode::local,now);nav.close_menu(now);}
                else if(hit==1){mode_picker=false;entering=true;flight_entry=settings.tracking_flight;notice.clear();}
                else if(hit==2)mode_picker=false;
            }}
            else if(nav.menu_open){if(tap){Settings changed=settings;bool update=true;
                switch(ui::plus_settings_hit(action->x,action->y)){
                    case 0:mode_picker=true;update=false;break;
                    case 1:location_setup=true;setup_page=true;update=false;break;
                    case 2:case 3:case 4:case 5:case 6:case 7:update=ui::plus_settings_update(unsigned(ui::plus_settings_hit(action->x,action->y)),changed);break;
                    case 8:location_setup=false;setup_page=true;update=false;break;
                    case 9:nav.close_menu(now);nav.sleep(now);update=false;break;case 10:nav.close_menu(now);update=false;break;default:update=false;
                }if(update)save(changed);
            }}
            else if(aircraft_detail.active()){
                const bool selected=tap&&aircraft_detail.kind==ui::DetailKind::airline&&valid_icao24(aircraft_detail.aircraft.icao24)&&action->x>=758&&action->x<1252&&action->y>=420&&action->y<492;
                if(selected){const auto a=aircraft_detail.aircraft;aircraft_detail={};select(a.icao24,0);data.selected_aircraft=PositionedAircraft{a,settings.location&&a.position?distance_km(*settings.location,*a.position):0.,0};data.selected_icao24=a.icao24;choose_page(nav,0,now);}
                Settings changed=settings;if(!selected)ui::plus_detail_touch(aircraft_detail,changed,action->gesture,action->x,action->y,&data);
                if(changed.interest.watchlist.size()!=settings.interest.watchlist.size())save(std::move(changed));
                if(!aircraft_detail.active())nav.touch_activity(now);
            }
            else if(airport_details){
                const auto count=ui::airport_pages(*airport_details,800,settings.language=="de");
                const int x=action->x,y=action->y;
                const bool overview=airport_page==0,map=airport_page==count-1;
                if(tap&&overview&&settings.weather_enabled&&x>=1030&&x<1256&&y>=626&&y<682){weather_airport=std::make_shared<Airport>(*airport_details);airport_details.reset();controls.browser={};controls.weather_location_details=false;choose_page(nav,4,now);}
                else if(tap&&((overview&&((x<66&&y<60)||(x>=24&&x<300&&y>=626&&y<682)))||
                        (map&&x>=1026&&x<1256&&y>=635&&y<700)||
                        (!overview&&!map&&ui::airport_back_hit(800,square.first,square.second))))airport_details.reset();
                else if(tap&&overview&&x>=328&&x<720&&y>=626&&y<682)airport_page=count-1;
                else if(tap&&map&&((x<66&&y<60)||(x>=24&&x<260&&y>=635&&y<700)))airport_page=0;
                else if(map&&airport_map_action(*airport_details,*action)){}
                else if(action->gesture==Gesture::left||action->gesture==Gesture::up)airport_page=(airport_page+1)%count;
                else if(action->gesture==Gesture::right||action->gesture==Gesture::down)airport_page=(airport_page+count-1)%count;
                if(!airport_details||airport_page!=count-1){airport_traffic_offset=0;airport_selected_icao24.clear();}
            }
            else if(route_details&&!nav.menu_open){
                if(tap&&ui::route_track_hit(1280,route_details->aircraft,action->x,action->y)&&request_tracking(route_details->aircraft,data.tracking)){
                    route_details.reset();close_route_overview();notice.clear();
                    tracking_near=false;candidate=0;controls.browser={};controls.held=false;
                    nav.change_mode(Mode::tracking,now);
                }else if(tap&&action->y>=90&&action->y<220&&(action->x<390||action->x>890)&&data.airports&&route_details->route){
                    const auto& route=*route_details->route;const auto& code=action->x<390?route.origin:route.destination;
                    for(const auto& airport:*data.airports)if(airport.icao==code||airport.iata==code||airport.id==code){airport_details=airport;airport_page=0;break;}
                }
                else if(((tap||action->gesture==Gesture::long_press)&&ui::route_back_hit(1280,action->x,action->y))||action->gesture==Gesture::right){route_details.reset();close_route_overview();}
            }
            else if(tap&&pressed_airline&&!needs_setup&&[&]{unsigned tab=0;return ui::plus_detail_hit(view_now(),action->x,action->y,tab)!=ui::DetailKind::alliance;}()){
                aircraft_detail.open(ui::DetailKind::airline,*pressed_airline,data,settings);
                nav.selected_icao24=aircraft_detail.aircraft.icao24;choose_page(nav,0,now);controls.menu=false;
            }
            else if(controls.browser.screen==ui::StatisticsScreen::overview&&tap&&action->x<210&&action->y<70){
                controls.browser.back(data);choose_page(nav,controls.browser.main?6:2,now);browser_selected.reset();
            }
            else if(controls.browser.screen==ui::StatisticsScreen::timeline&&tap&&action->x<210&&action->y<70){controls.browser.back(data);choose_page(nav,2,now);}
            else if(controls.browser.screen>=ui::StatisticsScreen::nearby&&controls.browser.screen<=ui::StatisticsScreen::daily){
                auto& browser=controls.browser;if(tap)notice.clear();
                if(tap&&action->x<210&&action->y<70){browser.back(data);if(browser.screen==ui::StatisticsScreen::none)choose_page(nav,2,now);}
                else if(action->gesture==Gesture::up)browser.scroll(4);
                else if(action->gesture==Gesture::down)browser.scroll(-4);
                else if(browser.main&&(action->gesture==Gesture::left||action->gesture==Gesture::right)){browser.screen=ui::StatisticsScreen::none;nav.interact(action->gesture,now,data.traffic.population);}
                else if(tap&&action->y>=74&&action->y<135){
                    if(browser.screen==ui::StatisticsScreen::nearby){browser.sort=static_cast<NearbySort>(std::clamp((action->x-24)/410,0,2));if(browser.main){browser.main_sort=browser.sort;Settings changed=settings;changed.nearby_sort=browser.sort==NearbySort::altitude?"altitude":browser.sort==NearbySort::speed?"speed":"distance";save(std::move(changed));}browser.nearby_scroll=0;}
                    else{browser.tab=std::min(browser.screen==ui::StatisticsScreen::daily?2u:1u,unsigned(std::max(0,action->x-24))*(browser.screen==ui::StatisticsScreen::daily?3:2)/1232);if(browser.screen==ui::StatisticsScreen::groups)browser.group_tab=browser.tab;}
                    browser.refresh(data);
                }else if(tap&&action->y>=204&&action->y<644){
                    const unsigned index=browser.offset()+unsigned(action->y-204)/88;
                    if(index<browser.rows.size()){const auto row=browser.rows[index];
                        const auto asset_prefix=std::to_string(unsigned(browser.screen))+":"+std::to_string(browser.tab)+":";const StatisticsAsset* asset=nullptr;for(const auto& a:data.statistics_assets)if(a.key==row.key&&(a.fingerprint.empty()||a.fingerprint.compare(0,asset_prefix.size(),asset_prefix)==0)){asset=&a;break;}
                        if(browser.screen==ui::StatisticsScreen::nearby){
                            browser_selected=PositionedAircraft{row.aircraft,row.distance,0};browser_contact=data.traffic.last_success;select(row.key,0);data.selected_aircraft=browser_selected;data.selected_icao24=row.key;browser.return_screen=ui::StatisticsScreen::nearby;browser.screen=ui::StatisticsScreen::overview;controls.menu=false;
                        }else if(browser.screen==ui::StatisticsScreen::groups){browser.filter_kind=browser.tab==0?1:2;browser.filter=row.key;browser.filter_label=row.name;browser.group_tab=browser.tab;browser.sort=NearbySort::distance;browser.nearby_scroll=0;browser.screen=ui::StatisticsScreen::nearby;browser.refresh(data);}
                        else if(browser.tab<2){aircraft_detail.open(browser.tab==0?ui::DetailKind::airline:ui::DetailKind::type,statistics_detail_aircraft(row),data,settings);if(asset){aircraft_detail.catalog=asset->catalog;if(browser.tab==0)aircraft_detail.logo=asset->image;else aircraft_detail.neutral=asset->image;}}
                        else if(asset&&asset->airport){airport_details=*asset->airport;airport_page=0;}else notice=settings.language=="de"?"Flughafendetails fehlen im lokalen Katalog":"Airport details are not present in the local catalog";
                    }
                }
            }
            else if(tap&&nav.page==0&&nav.mode==Mode::local&&data.selected_aircraft&&action->x>=260&&action->x<323&&action->y>=410&&action->y<472){
                Settings changed=settings;if(ui::detail_toggle_watchlist(changed,data.selected_aircraft->aircraft,false))save(std::move(changed));
            }
            else if(nav.mode==Mode::tracking&&!needs_setup){
                const auto& candidates=data.tracking.record.candidates;
                if(action->gesture==Gesture::long_press)controls.reveal(now);
                else if(!candidates.empty()&&(action->gesture==Gesture::up||action->gesture==Gesture::down)){
                    candidate=(candidate+candidates.size()+(action->gesture==Gesture::down?1:candidates.size()-1))%candidates.size();
                }else if(!candidates.empty()&&tap&&action->y>=260&&action->y<445)choose_tracking(candidates[candidate%candidates.size()].icao24);
                else if(tap&&nav.page==1&&ui::tracking_map_mode_hit(1280,action->x,action->y)>=0)tracking_near=ui::tracking_map_mode_hit(1280,action->x,action->y)==1;
                else ui::tracking_navigation(nav,data.tracking,1280,action->gesture,action->x,action->y,now);
            }
            else if(tap&&!needs_setup&&controls.browser.screen==ui::StatisticsScreen::timeline){
                if(action->y>=642&&action->y<681&&action->x>=24&&action->x<514)controls.timeline_mode=std::array<const char*,3>{{"aircraft","airlines","types"}}[(action->x-24)/166];
                else if(data.history&&action->y>=12&&action->y<65){
                    auto dates=data.history->dates;if(std::find(dates.begin(),dates.end(),data.today.day)==dates.end())dates.insert(dates.begin(),data.today.day);
                    std::sort(dates.begin(),dates.end(),std::greater<std::string>());const auto at=std::find(dates.begin(),dates.end(),data.history->period);
                    if(at!=dates.end()){const auto index=unsigned(at-dates.begin());if(action->x>=970&&action->x<1025&&index+1<dates.size())controls.timeline_period=dates[index+1];else if(action->x>=1200&&index>0)controls.timeline_period=dates[index-1];}
                }
            }
            else if(tap&&action->y>=686){const auto visible=ui::selected_screen_pages(settings,nav.mode,1280);for(unsigned i=0;i<visible.size();++i)if(std::abs(action->x-(640+int(i)*20-int(visible.size()-1)*10))<=10){choose_page(nav,visible[i],now);break;}}
            else if(tap&&!needs_setup&&nav.page==1&&nav.mode==Mode::local){const auto view=view_now();const auto control=ui::plus_radar_control_hit(view,controls,action->x,action->y);
                if(control>=20&&control<25){nav.radar_filter=static_cast<RadarQuickFilter>(control-20);controls.range_menu=false;dirty=true;}
                else if(control==1)controls.range_menu=!controls.range_menu;else if(control==4){Settings changed=settings;changed.selected_card_expanded=!settings.selected_card_expanded;save(changed);}
                else if(control>=10&&control<=12){Settings changed=settings;changed.radius=static_cast<Radius>(std::array<unsigned,3>{{10,25,50}}[control-10]);save(changed);controls.range_menu=false;}
                else{controls.range_menu=false;const auto id=ui::plus_radar_hit(view,action->x,action->y);if(!id.empty())select(id,1);else if(const auto* airport=ui::plus_airport_hit(view,action->x,action->y)){airport_details=*airport;airport_page=0;}}
            }
            else if(tap&&!needs_setup&&[&]{unsigned tab=0;const auto kind=ui::plus_detail_hit(view_now(),action->x,action->y,tab);if(kind==ui::DetailKind::none||kind==ui::DetailKind::airline)return false;
                const auto* displayed=ui::plus_visible_aircraft(view_now());if(!displayed)return false;
                aircraft_detail.open(kind,*displayed,data,settings,tab);nav.selected_icao24=aircraft_detail.aircraft.icao24;controls.menu=false;return true;}()){}
            else if(tap&&ui::route_link_hit(view_now(),1280,action->x,action->y)){
                route_details=RouteOverviewSnapshot{};route_details->aircraft=data.selected_aircraft->aircraft;route_details->route=data.selected_route;route_details->contact=data.selected_contact;
                nav.selected_icao24=data.selected_icao24;show_route_overview(route_details->aircraft,*route_details->route,route_details->contact);controls.menu=false;
            }
            else if(tap&&!needs_setup&&nav.page==2&&ui::statistics_card_hit(action->x,action->y,ui::statistics_live_current(data,now)&&!data.now.aircraft_count)>=0){
                const auto card=ui::statistics_card_hit(action->x,action->y,ui::statistics_live_current(data,now)&&!data.now.aircraft_count);controls.menu=false;
                if(card==1||card==5)controls.browser.open(ui::StatisticsScreen::groups,data,card==5?1:0);
                else if(card>=2&&card<=4&&ui::statistics_live_current(data,now)&&ui::statistics_aircraft(data,unsigned(card))){
                    browser_selected=*ui::statistics_aircraft(data,unsigned(card));browser_contact=data.traffic.last_success;
                    const auto id=browser_selected->aircraft.icao24;select(id,0);data.selected_aircraft=browser_selected;data.selected_icao24=id;
                    controls.browser.open(ui::StatisticsScreen::overview,data);choose_page(nav,0,now);
                }
                else if(card<6)controls.browser.open(ui::StatisticsScreen::nearby,data,card==3?1:card==4?2:0);
                else if(card==6){controls.browser.open(ui::StatisticsScreen::timeline,data);controls.timeline_period.clear();}
                else controls.browser.open(ui::StatisticsScreen::daily,data,unsigned(card-7));
            }
            else if(tap&&!needs_setup&&nav.page==4){
                if(controls.weather_location_details){if(action->x<240&&action->y>=66&&action->y<135)controls.weather_location_details=false;else if(weather_airport&&action->x>=24&&action->x<=454&&action->y>=390&&action->y<=450){weather_airport.reset();controls.weather_location_details=false;}}
                else if(action->x<900&&action->y>=60&&action->y<130)controls.weather_location_details=true;
            }
            else if(tap&&!needs_setup&&nav.page==5){
                if(sky_interaction.candidates.empty()&&ui::sky_flybys_toggle_hit(action->x,action->y,sky_interaction.upcoming_flybys))
                    sky_interaction.upcoming_flybys=!sky_interaction.upcoming_flybys;
                else if(sky_interaction.upcoming_flybys){/* Forecast rows are read-only. */}
                else if(action->y>=76&&action->y<130&&action->x>=686&&action->x<986){Settings changed=settings;const std::array<unsigned,5> ranges{{15,30,60,90,10}};auto at=std::find(ranges.begin(),ranges.end(),settings.sky_elevation);changed.sky_elevation=ranges[(at==ranges.end()?0:unsigned(at-ranges.begin())+1)%ranges.size()];save(std::move(changed));sky_interaction={};}
                else if(action->y>=76&&action->y<130&&action->x>=400&&action->x<670){Settings changed=settings;const std::array<double,5> ranges{{10,20,30,50,100}};auto at=std::find(ranges.begin(),ranges.end(),settings.sky_distance_km);changed.sky_distance_km=ranges[(at==ranges.end()?0:unsigned(at-ranges.begin())+1)%ranges.size()];save(std::move(changed));sky_interaction={};}
                else if(ui::sky_reset_hit(1280,action->x,action->y)){controls.sky_centre=settings.sky_bearing;sky_interaction={};}else select(ui::sky_tap(view_now(),1280,action->x,action->y,sky_interaction),5);}
            else if(tap&&!needs_setup&&nav.page==0&&action->x>=650&&action->x<865&&action->y>=185&&action->y<235&&data.selected_aircraft&&data.selected_aircraft->aircraft.catalog&&!data.selected_aircraft->aircraft.catalog->special_name.empty()){choose_page(nav,2,now);nav.statistics=StatsPage::today;previous_page=2;}
            else if(action->gesture==Gesture::left||action->gesture==Gesture::right){controls.menu=false;controls.range_menu=false;nav.interact(action->gesture,now,data.traffic.population);}
            else if(action->gesture==Gesture::up||action->gesture==Gesture::down){
                if(nav.mode==Mode::local&&nav.page==0){
                    auto* pinned=controls.browser.screen==ui::StatisticsScreen::overview?&browser_selected:nullptr;
                    if(ui::plus_cycle_aircraft(nav,data,action->gesture,now,pinned)&&pinned)browser_contact=data.selected_contact;
                }else nav.interact(action->gesture,now,data.traffic.population);
            }
            else if(action->gesture==Gesture::long_press)controls.reveal(now);
            // Unassigned taps do not open the main menu; only the ellipsis does.
        }
        if(released){
            pressed_airport_map={};
            if(controls.browser.screen!=ui::StatisticsScreen::overview)controls.browser.refresh(data);
        }
    }
    // Read the first touch sample before replacing the visible row model. This
    // also protects a press that arrives in the same tick as a feed refresh.
    if(browser_snapshot_pending&&!raw_pressed&&controls.browser.screen!=ui::StatisticsScreen::overview){controls.browser.refresh(data);browser_snapshot_pending=false;}
    if(controls.held||controls.browser.screen==ui::StatisticsScreen::overview)nav.touch_activity(now);
    if(browser_selected&&!data.applied_altitude_filter.allows(browser_selected->aircraft))browser_selected.reset();
    if(controls.browser.screen==ui::StatisticsScreen::overview&&browser_selected){
        nav.selected_icao24=browser_selected->aircraft.icao24;
        if(data.selected_aircraft&&data.selected_aircraft->aircraft.icao24==nav.selected_icao24){browser_selected=data.selected_aircraft;browser_contact=data.selected_contact;}
        else {ui::prepare_aircraft_details(data,nav.selected_icao24,true);data.selected_aircraft=browser_selected;data.selected_icao24=nav.selected_icao24;data.selected_contact=browser_contact;}
    }
    if(aircraft_detail.active()){
        if((nav.mode!=Mode::local&&aircraft_detail.kind!=ui::DetailKind::airline)||needs_setup||entering)aircraft_detail={};
        else {nav.selected_icao24=aircraft_detail.aircraft.icao24;nav.touch_activity(now);}
    }
    if(route_details){if(nav.mode!=Mode::local||needs_setup||entering){route_details.reset();close_route_overview();}else{nav.selected_icao24=route_details->aircraft.icao24;nav.touch_activity(now);}}
    nav.auto_rotate=settings.auto_rotate&&!(nav.page==5&&sky_interaction.upcoming_flybys)&&!airport_mode_overview&&!controls.weather_location_details&&!controls.held&&!controls.menu&&!controls.range_menu&&!airport_details&&!route_details&&!aircraft_detail.active()&&(controls.browser.screen==ui::StatisticsScreen::none||(controls.browser.main&&controls.browser.screen==ui::StatisticsScreen::nearby));
    for(unsigned i=0;i<3;++i)nav.set_duration(i,(nav.mode==Mode::local?settings.screen_seconds:settings.tracking_screen_seconds)[i]);
    if(nav.mode==Mode::tracking)ui::configure_tracking_navigation(nav,settings,data.tracking);else nav.set_screens(settings.screen_enabled);
    if(settings.mode==applied&&settings.tracking_flight==applied_flight&&(settings.mode!=nav.mode||(nav.mode==Mode::tracking&&!data.tracking.record.requested.empty()&&settings.tracking_flight!=data.tracking.record.requested))){Settings changed=settings;changed.mode=nav.mode;if(nav.mode==Mode::tracking)changed.tracking_flight=data.tracking.record.requested;if(store.save(changed)){settings=std::move(changed);applied=settings.mode;applied_flight=settings.tracking_flight;}else notice="Could not save settings";}
    const auto brightness=night.brightness(settings.brightness);board_display().brightness(brightness);board_display().sleep(nav.display_sleeping());
    metrics.page=nav.page;metrics.alliance_offset=aircraft_detail.alliance_offset;metrics.tracking=nav.mode==Mode::tracking;metrics.brightness=brightness;metrics.sleeping=nav.display_sleeping();metrics.weather_target=nav.mode==Mode::airport?mode_airport:weather_airport;metrics.statistics_request=nav.mode==Mode::local&&nav.page==2?controls.browser.request():StatisticsRequest{};metrics.timeline_visible=nav.mode==Mode::local&&controls.browser.screen==ui::StatisticsScreen::timeline;if(!airport_details)metrics.airport_target.reset();else if(!metrics.airport_target||metrics.airport_target->id!=airport_details->id)metrics.airport_target=std::make_shared<Airport>(*airport_details);metrics.detail_target=aircraft_detail.active()?std::optional<Aircraft>{aircraft_detail.aircraft}:std::nullopt;metrics.timeline_period=controls.timeline_period;metrics.timeline_mode=controls.timeline_mode;
    metrics.airport_map_visible=airport_details&&airport_page+1==ui::airport_pages(*airport_details,800,settings.language=="de");
    const auto* shown_airport=nav.mode==Mode::airport?(nav.page==1&&!airport_mode_overview?mode_airport.get():nullptr):
        (metrics.airport_map_visible?&*airport_details:nullptr);
    if(shown_airport&&dirty){
        auto view=view_now();view.airport_details=shown_airport;
        const auto* selected=ui::airport_map_selection(ui::airport_map_traffic(view),airport_selected_icao24);
        airport_selected_icao24=selected?selected->aircraft.icao24:std::string{};
    }
    if(shown_airport)metrics.airport_selected_icao24=airport_selected_icao24;
    else if(nav.mode!=Mode::airport&&!airport_details)metrics.airport_selected_icao24.clear();
    metrics.night_enabled=settings.night.enabled;metrics.night_time_valid=local_time.has_value();metrics.night_mode=night.behavior();metrics.night_scheduled=night.scheduled_behavior();
    metrics.tracking_near=tracking_near;
    publish_health();
    const bool clock_visible=nav.clock_active(now)&&!needs_setup&&!entering&&(nav.night_clock()||!nav.menu_open)&&!nav.display_sleeping();
    auto clock_time=local_time;
    if(nav.mode==Mode::airport&&!nav.night_clock()&&nav.page==3){
        std::tm airport_time{};
        if(mode_airport&&data.weather&&distance_km(data.weather->location,mode_airport->position)<.1&&local_device_time(data.weather->timezone,epoch,airport_time))clock_time=airport_time;
        else if(epoch>=1704067200){if(const auto* utc=std::gmtime(&epoch))clock_time=*utc;}
    }
    dirty=ui::update_clock_animation(clock_animation,settings,clock_time,clock_visible,now,1280)||dirty;
    if(setup_response_pending()&&!dirty&&next_frame)return;
    if(nav.display_sleeping()||(!dirty&&now<next_frame))return;
    next_frame=now+(nav.clock_active(now)?3600000:nav.page==1||nav.page==5?1000:nav.page==4||nav.page==7?10000:5000);
    if(controls.browser.screen!=ui::StatisticsScreen::overview&&!aircraft_detail.active()&&!nav.manual_selection(now)&&data.selected_aircraft)nav.selected_icao24=data.selected_aircraft->aircraft.icao24;
    if(nav.mode==Mode::local&&(nav.manual_selection(now)||!data.selected_aircraft)){
        const auto wanted=nav.selected_icao24.empty()&&!data.traffic.population.empty()?data.traffic.population.front().aircraft.icao24:nav.selected_icao24;
        ui::prepare_aircraft_details(data,wanted,true);if(data.selected_aircraft)nav.selected_icao24=data.selected_aircraft->aircraft.icao24;
    }
    if(nav.mode==Mode::tracking&&data.tracking.record.state==TrackingState::idle)nav.change_mode(Mode::local,now);
    const auto started=micros();ui::Canvas canvas(pixels,1280,720);canvas.set_theme(settings);TransferProgress transfer;const bool usb=usb_sd_progress(transfer,now);
    unsigned airport_page_rendered=0;
    AirportMapTouchFrame airport_map_rendered;
    if(usb||livery_update_progress(transfer)||firmware_update_progress(transfer)){
        firmware_presented=false;
        radar_motion.clear();
        presented_airline.reset();
        clock_animation.active=false;clock_animation.painted=false;
        ui::invalidate_plus_map_cache();ui::Canvas square(auxiliary,800);square.set_theme(settings);ui::render_transfer(square,transfer,usb);canvas.clear(ui::background);for(unsigned y=0;y<720;++y)for(unsigned x=0;x<720;++x)pixels[y*1280+x+280]=auxiliary[(y*800/720)*800+x*800/720];
    }else if(firmware_prompt.active()){
        firmware_prompt.render(canvas,settings);
        presented_airline.reset();firmware_presented=true;
    }else{
        firmware_presented=false;
        auto view=view_now();view.clock_time=clock_time;view.clock_animation=&clock_animation;view.location_setup=location_setup;view.setup_ap=setup_access_point_active();view.setup_target=view.setup_connected?"http://"+std::string(WiFi.localIP().toString().c_str())+"/":"http://192.168.4.1/";if(location_setup)view.setup_target+="#location";
        view.flight_entry=entering?&flight_entry:nullptr;view.candidate_index=candidate;view.airport_details=airport_details?&*airport_details:nullptr;view.airport_page=airport_page;
        view.plus_mode_picker=mode_picker;
        if(nav.mode==Mode::airport){
            view.airport_details=mode_airport.get();view.weather_airport=mode_airport.get();
            view.airport_mode_overview=airport_mode_overview;view.airport_board_arrivals=airport_board_arrivals;
            if(!needs_setup&&!entering&&!nav.menu_open&&!nav.night_clock()&&!airport_mode_overview)airport_page_rendered=nav.page;
        }
        if(view.airport_details&&airport_runway_id==view.airport_details->id)view.airport_runway=airport_runway;
        view.airport_traffic_offset=airport_traffic_offset;
        view.airport_selected_icao24=airport_selected_icao24;
        if(view.airport_details&&!needs_setup&&!entering&&!nav.menu_open&&!clock_visible&&
           (airport_page_rendered==1||(nav.mode!=Mode::airport&&metrics.airport_map_visible))){
            airport_map_rendered={view.airport_details->id,view.airport_selected_icao24,data.airport_traffic,data.airport_map,data.airport_basemap,now,view.airport_traffic_offset};
        }
        if(route_details){if(data.route_overview.aircraft.icao24==route_details->aircraft.icao24)*route_details=data.route_overview;view.route_details=&*route_details;}
        if(nav.mode==Mode::local&&nav.page==1&&!nav.menu_open&&!nav.clock_active(now)&&!needs_setup&&!entering&&
           !airport_details&&!route_details&&!aircraft_detail.active()&&!device_menu.active()&&
           (controls.browser.screen==ui::StatisticsScreen::none||controls.browser.screen==ui::StatisticsScreen::overview)){
            ui::update_radar_motion(radar_motion,view,1280);
            if(radar_motion.moving())next_frame=now+ui::RadarMotion::frame_interval;
        }else if(nav.mode==Mode::local&&settings.radar_prediction&&!needs_setup)ui::update_radar_motion(radar_motion,view,1280);
        else radar_motion.clear();
        if(device_menu.active())device_menu.render(canvas);
        else{
            ui::render_plus(canvas,view,controls,auxiliary,true,&presented_airline);
            if(needs_setup)ui::render_offline_settings_entry(canvas,settings.language=="de");
        }
    }
    canvas.rotate(landscape_rotation);const bool ok=board_display().flush(0,0,1280,720,pixels);record(started,ok);if(ok){++frame_sequence;frame_at=now;rotation=landscape_rotation;presented_airport_page=airport_page_rendered;presented_airport_map=std::move(airport_map_rendered);}else{ready=false;board_display().sleep(true);}
}

}
#endif
