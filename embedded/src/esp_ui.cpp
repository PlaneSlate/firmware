#include "planeslate/screen_rotation.hpp"
#if !defined(PLANESLATE_PLUS)
#include "planeslate/device_settings.hpp"
#include "esp_usb_sd.hpp"
#include "esp_livery_update.hpp"
#include "esp_firmware_update.hpp"
#include "esp_firmware_notice.hpp"
#include "esp_mini_diagnostics.hpp"
#include "esp_ui.hpp"
#include "planeslate/sky_view.hpp"
#include "esp_setup.hpp"
#include "esp_board.hpp"
#include "esp_live.hpp"
#include "product.hpp"
#include "planeslate/ui.hpp"
#include "planeslate/round_details.hpp"
#include "planeslate/display_frame.hpp"
#include <Arduino.h>
#include <mutex>
#include <cmath>
#include <WiFi.h>
#include <esp_heap_caps.h>
namespace planeslate::esp {
namespace {
std::uint16_t* pixels=nullptr;
#if defined(PLANESLATE_MINI)
std::uint16_t* radar_backdrop=nullptr;
bool radar_backdrop_attempted=false;
#endif
std::uint32_t frame_sequence=0,frame_at=0;
double frame_rotation=0;
std::uint16_t* rotation_scratch=nullptr;
double rotation_target=0;
double rotation_requested=-1;
Millis rotation_retry_at=0;

ui::Gestures gestures;
MapGestures map_gestures,clock_taps,sky_gestures;
double sky_centre=180;
ui::SkyInteraction sky_interaction;
unsigned sky_previous_page=99;
unsigned sky_default=999;
bool sky_navigation=false;
unsigned today_highlight_index=0;
NightMode night_mode;
bool clock_contact=false,raw_contact=false,clock_exit_contact=false;
ui::ClockAnimation clock_animation;
MapExploration exploration;
ui::RadarMotion radar_motion;
bool was_map=false;
LiveSnapshot data;
bool ready=false,touch_ready=false,setup_page=false,consume_wake=false;
ui::DeviceSettingsMenu device_menu;
FirmwarePrompt firmware_prompt;
bool micro_firmware_requested=false;
ui::Gestures settings_hold;
Millis next_touch=0,next_frame=0;
Millis next_interaction_frame=0;
bool frame_dirty=false;
std::string notice,flight_entry;
bool entering_flight=false;
bool mini_mode_picker=false,mini_airport_arrivals=true;
unsigned candidate_index=0;
bool tracking_near=false;
bool location_setup=false;
std::optional<Navigation> touch_navigation;
UiHealth health_metrics,published_health;
#if defined(PLANESLATE_MINI)
Millis proximity_opened_at=0;
#endif
std::mutex health_mutex;
void publish_health(){std::lock_guard<std::mutex> guard(health_mutex);published_health=health_metrics;}
std::uint64_t render_total_us=0;
void rendered(std::uint32_t started,bool ok){
    const auto elapsed=static_cast<unsigned>(micros()-started);health_metrics.last_us=elapsed;render_total_us+=elapsed;
    ++health_metrics.count;health_metrics.mean_us=render_total_us/health_metrics.count;if(!ok)++health_metrics.errors;
}
std::optional<Aircraft> special_details;
std::optional<RouteOverviewSnapshot> route_details;
std::optional<Airport> airport_details;
std::string mini_airport_aircraft;
std::string airport_runway,airport_runway_id;
unsigned airport_page=0;
unsigned special_detail_page=0;
ui::SpecialViewState special_view;
ui::RoundDetails round_details;
std::string round_route_key;
}
const MapExploration& map_exploration(){return exploration;}
std::string selected_airport_id(){return airport_details?airport_details->id:std::string{};}
unsigned aircraft_detail_kind(){auto kind=round_details.aircraft.kind;if(kind==ui::DetailKind::sources)kind=round_details.aircraft.parent;return unsigned(kind);}
UiHealth ui_health(){std::lock_guard<std::mutex> guard(health_mutex);auto out=published_health;out.display=ready;out.touch=touch_ready;return out;}
std::uint8_t* capture_display(std::size_t& bytes){
    bytes=0;
    // Setup HTTP and UI rendering run on the same loop task. Copy once here;
    // later renders must not mutate a snapshot being sent over several ticks.
    if(!ready||!frame_sequence)return nullptr;
    const auto size=ui::display_frame_bytes(product.width);
    auto* image=static_cast<std::uint8_t*>(heap_caps_malloc(size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(!image)return nullptr;
    if(!ui::encode_display_frame(image,size,pixels,product.width,frame_sequence,frame_at,frame_rotation)){heap_caps_free(image);return nullptr;}
    bytes=size;return image;
}
bool start_ui(){
    start_board_io();
    ready=board_display().initialize();
    touch_ready=start_board_touch();
    if(!ready)return false;
    pixels=static_cast<std::uint16_t*>(heap_caps_malloc(product.width*product.height*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(!pixels){ready=false;board_display().sleep(true);return false;}
    return true;
}
void tick_ui(Settings& settings,SettingsStore& store,Navigation& nav,Millis now){
    health_metrics.page=nav.page;health_metrics.tracking=nav.mode==Mode::tracking;health_metrics.brightness=settings.brightness;health_metrics.sleeping=nav.sleeping;
    if(!ready)return;round_details.display_size=product.width;
    rotation_target=settings.screen_rotation;
    if(rotation_requested!=settings.screen_rotation){rotation_requested=settings.screen_rotation;rotation_retry_at=0;}
    if(!quarter_rotation(rotation_target)&&!rotation_scratch){
        if(now>=rotation_retry_at){
            rotation_scratch=static_cast<std::uint16_t*>(heap_caps_malloc(product.width*product.height*sizeof(*pixels),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
            rotation_retry_at=now+5000;
        }
        if(!rotation_scratch){rotation_target=quarter_rotation(frame_rotation)?frame_rotation:0;notice="Not enough PSRAM to apply screen rotation";}
    }
    if(quarter_rotation(rotation_target)&&rotation_scratch){heap_caps_free(rotation_scratch);rotation_scratch=nullptr;}


    if(round_details.active())nav.touch_activity(now);
    static bool installation_visible=false;
    TransferProgress transfer;
    const bool usb=usb_sd_progress(transfer,now);
    if(usb||livery_update_progress(transfer)||firmware_update_progress(transfer)){
        clock_animation.active=false;clock_animation.painted=false;
        installation_visible=true;
        static Millis next_transfer_frame=0;if(now<next_transfer_frame)return;next_transfer_frame=now+500;
        const auto render_started=micros();ui::Canvas canvas(pixels,product.width);canvas.set_theme(settings);ui::render_transfer(canvas,transfer,usb);canvas.rotate(rotation_target,rotation_scratch);
        board_display().brightness(settings.brightness);board_display().sleep(false);
        const bool flushed=board_display().flush(0,0,product.width,product.height,pixels);rendered(render_started,flushed);
        if(!flushed){ready=false;board_display().sleep(true);}
        else{++frame_sequence;frame_at=now;frame_rotation=rotation_target;}return;
    }
    // A completed installation must replace the progress frame immediately.
    bool redraw=installation_visible||rotation_target!=frame_rotation;installation_visible=false;
    const auto utc=std::time(nullptr);
    // Clock and schedule share exactly the same validated local-time conversion.
    static std::time_t local_epoch=0;static std::string local_zone;
    static std::optional<std::tm> local_time;
    if(utc!=local_epoch||local_zone!=settings.timezone_name){
        std::tm local{};local_time=local_device_time(settings.timezone_name,utc,local)?std::optional<std::tm>{local}:std::nullopt;
        local_epoch=utc;local_zone=settings.timezone_name;
    }
    const auto previous_night=night_mode.behavior();
    auto night_settings=settings.night;
    if(setup_page||entering_flight||device_menu.active()||settings.ssid.empty()||!settings.location)night_settings.enabled=false;
    nav.configure_night(night_mode.update(night_settings,local_time,now),now);
    redraw=redraw||previous_night!=night_mode.behavior();
    const bool was_clock=nav.clock_active(now);
    nav.configure_clock(nav.mode==Mode::airport?settings.airport_screen_enabled[3]:nav.mode==Mode::local&&settings.clock_enabled,
        settings.clock_duration,nav.mode==Mode::local&&settings.clock_permanent,now);
    static bool previous_clock=false;
    const bool active_clock=nav.clock_active(now);
    redraw=redraw||previous_clock!=active_clock||was_clock!=active_clock;previous_clock=active_clock;
    const bool clock_visible=active_clock&&!setup_page&&!entering_flight&&(nav.night_clock()||!nav.menu_open)&&!nav.display_sleeping();
    redraw=ui::update_clock_animation(clock_animation,settings,local_time,clock_visible,now,product.width)||redraw;
    auto open_clock=[&]{if(touch_navigation&&touch_navigation->mode==nav.mode&&touch_navigation->page==nav.page)nav=*touch_navigation;nav.show_clock(now);touch_navigation.reset();};
    static Mode applied_mode=Mode::local;
    static std::string applied_flight;
    if(settings.mode!=applied_mode||settings.tracking_flight!=applied_flight) {
        mini_mode_picker=false;
        if(settings.mode==Mode::tracking&&!settings.tracking_flight.empty()) {
            if(request_tracking(settings.tracking_flight,data.tracking)){
                nav.change_mode(Mode::tracking,now);tracking_near=false;candidate_index=0;
                entering_flight=false;special_details.reset();redraw=true;
            }
        }else if(settings.mode==Mode::local&&nav.mode!=Mode::local){stop_tracking();nav.change_mode(Mode::local,now);redraw=true;}
        applied_mode=settings.mode;applied_flight=settings.tracking_flight;
    }
    const auto mode_airport=nav.mode==Mode::airport&&data.mode_airport_code==settings.airport_mode_code?data.mode_airport:nullptr;
    if(nav.mode==Mode::airport)nav.configure_airport(settings.airport_screen_enabled,settings.airport_screen_seconds,now);
    nav.configure_weather(nav.mode==Mode::airport?settings.airport_screen_enabled[2]:nav.mode==Mode::local&&settings.weather_enabled,
        settings.weather_rotate,settings.weather_screen_seconds);
    nav.configure_extra(5,product.width==800&&settings.sky_enabled&&nav.mode==Mode::local,settings.sky_rotate,settings.sky_seconds);
    nav.configure_extra(today_over_page,nav.mode==Mode::local&&settings.today_over_enabled,true,settings.today_over_seconds);
    if(nav.page!=today_over_page)today_highlight_index=0;
    if(nav.page==5&&sky_previous_page!=5){sky_centre=settings.sky_bearing;sky_interaction={};redraw=true;}sky_previous_page=nav.page;
    if(sky_default!=settings.sky_bearing){sky_centre=settings.sky_bearing;sky_default=settings.sky_bearing;redraw=true;}
    if(settings.location)exploration.configure(*settings.location,settings.radius,settings.map_return_seconds,now);
    const ui::DeviceSettingsPort settings_port{
        [](){auto r=device_settings_status();return ui::DeviceSettingsReply{r.status,std::move(r.body)};},
        [now](const std::string& path,const std::string& body){auto r=device_settings_action(path,body,now);return ui::DeviceSettingsReply{r.status,std::move(r.body)};},
        [&]{return firmware_prompt.open(settings.language=="de",true);}};
    if(product.width==800&&nav.menu_open&&!device_menu.active()&&!setup_page&&!entering_flight){
        device_menu.open(false,settings_port);redraw=true;
    }
    if(device_menu.active())nav.menu_open=true;
    redraw|=device_menu.tick(now,settings_port);
    static bool firmware_visible=false;
    firmware_prompt.allow_automatic(settings.auto_firmware_checks);
    if((settings.auto_firmware_checks||micro_firmware_requested)&&
       !raw_contact&&!consume_wake&&!nav.display_sleeping()&&!nav.night_clock()&&touch_ready&&
       !nav.menu_open&&!setup_page&&!entering_flight&&!round_details.active()&&!route_details&&!airport_details&&
       !special_details&&!nav.radar_filter_open&&!settings.ssid.empty()&&settings.location)
        if(firmware_prompt.open(settings.language=="de",micro_firmware_requested))
            micro_firmware_requested=false;
    if(micro_firmware_requested&&!firmware_update_busy()){
        micro_firmware_requested=false;notice.clear();
        if(!firmware_prompt.active())notice=settings.language=="de"?"Keine Versionshinweise verfügbar":"No release notes available";
    }
    if(firmware_prompt.active()&&!nav.display_sleeping()){
        static ui::Gestures prompt_gestures;
        bool draw=!firmware_visible;
        if(draw){
            prompt_gestures.cancel();gestures.cancel();map_gestures.cancel();clock_taps.cancel();
            sky_gestures.cancel();settings_hold.cancel();clock_contact=false;clock_exit_contact=false;
            touch_navigation.reset();clock_animation.painted=false;
        }
        nav.touch_activity(now);
        if(now>=next_touch){
            next_touch=now+20;
            const auto sample=ui::orient_touch(board_touch().read(),product.width,frame_rotation);
            if(sample)raw_contact=sample->pressed;
            if(const auto action=prompt_gestures.sample(sample,now,product.width)){
                firmware_prompt.touch(product.width,product.height,*action);draw=true;
            }
        }
        if(firmware_prompt.active()){
            if(draw){
                const auto started=micros();ui::Canvas canvas(pixels,product.width);
                firmware_prompt.render(canvas,settings);canvas.rotate(rotation_target,rotation_scratch);
                const bool flushed=board_display().flush(0,0,product.width,product.height,pixels);
                rendered(started,flushed);
                if(!flushed){ready=false;board_display().sleep(true);}
                else{++frame_sequence;frame_at=now;frame_rotation=rotation_target;}
            }
            firmware_visible=true;return;
        }
    }
    if(firmware_visible){firmware_visible=false;redraw=true;}
    const bool map_touch=!nav.clock_active(now)&&!round_details.active()&&!route_details&&!airport_details&&product.width==800&&settings.location&&nav.mode==Mode::local&&nav.page==1&&!nav.menu_open&&!setup_page&&!entering_flight&&!nav.display_sleeping();
    const bool radar_screen=!nav.clock_active(now)&&!round_details.active()&&!route_details&&!airport_details&&!special_details&&
        nav.mode==Mode::local&&nav.page==1&&!nav.menu_open&&!setup_page&&!entering_flight&&!nav.display_sleeping();
    if(!radar_screen)nav.radar_filter_open=false;
    const bool sky_touch=product.width==800&&nav.page==5&&!nav.clock_active(now)&&!round_details.active()&&!route_details&&!airport_details&&!special_details&&!nav.menu_open&&!setup_page&&!entering_flight&&!nav.display_sleeping();
    if(!sky_touch)sky_gestures.cancel();
    if(map_touch!=was_map){gestures.cancel();map_gestures.cancel();was_map=map_touch;}
    if(touch_ready && now>=next_touch){next_touch=now+20;auto sample=ui::orient_touch(board_touch().read(),product.width,frame_rotation);
        const bool clock_allowed=nav.mode==Mode::local&&!nav.clock_active(now)&&!setup_page&&!entering_flight&&!nav.menu_open&&!nav.display_sleeping()&&!round_details.active()&&!route_details&&!airport_details&&!special_details&&!settings.ssid.empty()&&settings.location.has_value();
        static Mode dots_mode=nav.mode;static unsigned dots_page=nav.page;
        if(!clock_allowed||dots_mode!=nav.mode||dots_page!=nav.page){clock_taps.cancel();clock_contact=false;touch_navigation.reset();}
        dots_mode=nav.mode;dots_page=nav.page;
        const bool new_contact=sample&&sample->pressed&&!raw_contact;
        if(new_contact&&sky_touch)sky_navigation=!settings.sky_interactive||!ui::sky_pan_hit(800,sample->x,sample->y)||!sky_interaction.candidates.empty();
        if(new_contact&&nav.night_sleep()){
            night_mode.wake(nav,now);
            consume_wake=true;gestures.cancel();map_gestures.cancel();clock_taps.cancel();redraw=true;
        }
        if(nav.night_sleep()){consume_wake=true;gestures.cancel();map_gestures.cancel();clock_taps.cancel();}
        // Track a stationary single-finger hold independently of the active view.
        // The release belongs to the opening gesture, not to a settings row.
        if(product.width==800){
            if(device_menu.active()||entering_flight||consume_wake||nav.display_sleeping()||
               (sample&&sample->pressed&&sample->contacts!=1))settings_hold.cancel();
            else if(new_contact||settings_hold.touching()){
                const auto hold=settings_hold.sample(sample,now,product.width);
                if(hold&&hold->gesture==Gesture::long_press){
                    nav.menu_open=true;nav.touch_activity(now);device_menu.open(false,settings_port);
                    settings_hold.cancel();gestures.cancel();map_gestures.cancel();sky_gestures.cancel();clock_taps.cancel();
                    clock_contact=false;clock_exit_contact=false;touch_navigation.reset();
                    consume_wake=true;redraw=true;
                }
            }
        }
        clock_exit_contact=ui::update_clock_contact(clock_exit_contact,sample,new_contact,nav.clock_active(now)&&(nav.night_clock()||!nav.menu_open)&&!nav.sleeping);
        if(sample)raw_contact=sample->pressed;
        if(clock_allowed&&new_contact&&!consume_wake){
            if(sample->contacts==1&&ui::page_dots_hit(product.width,sample->x,sample->y))clock_contact=true;
            else if(!clock_contact&&clock_taps.pending_tap()){clock_taps.cancel();touch_navigation.reset();}
        }
        const bool clock_consumed=clock_contact||clock_taps.touching();
        mini_diag::touch_flags(raw_contact,clock_consumed,consume_wake);
        if(clock_consumed){gestures.cancel();map_gestures.cancel();}
        if(auto shortcut=clock_taps.sample(clock_contact?sample:std::nullopt,now,product.width,true)){
            redraw=true;
            if(shortcut->kind==MapGestureKind::double_tap)open_clock();
            else if(shortcut->kind==MapGestureKind::long_press){if(product.width!=800)nav.interact(Gesture::long_press,now,data.traffic.population);touch_navigation.reset();}
            else if(shortcut->kind==MapGestureKind::tap){
                if(!nav.clock_active(now))nav.interact(product.width==360?(nav.mode==Mode::local&&nav.page==2?Gesture::tap:Gesture::left):(shortcut->x<int(product.width/2)?Gesture::right:Gesture::left),now,data.traffic.population);
                touch_navigation.reset();
            }
        }
        if(sample&&sample->pressed){if(!touch_navigation)touch_navigation=nav;if(!nav.clock_active(now))nav.touch_activity(now);}
        if(nav.sleeping&&sample&&sample->pressed){nav.interact(Gesture::tap,now,data.traffic.population);consume_wake=true;gestures.cancel();redraw=true;}
        // Back is a button, not a swipe: act on contact before the generic
        // gesture detector can discard a slightly moving tap. Consume the
        // complete contact so release cannot act on the underlying screen.
        if(!nav.clock_active(now)&&!consume_wake&&airport_details&&sample&&sample->pressed&&sample->contacts==1&&ui::airport_back_hit(product.width,sample->x,sample->y)){
            airport_details.reset();gestures.cancel();map_gestures.cancel();consume_wake=true;redraw=true;nav.touch_activity(now);
        }
        if(!nav.clock_active(now)&&!consume_wake&&route_details&&sample&&sample->pressed&&sample->contacts==1&&
           ui::route_back_hit(product.width,sample->x,sample->y)){
            route_details.reset();close_route_overview();gestures.cancel();map_gestures.cancel();consume_wake=true;redraw=true;
        }
        if(radar_screen&&new_contact&&!consume_wake&&!clock_consumed&&sample->contacts==1&&
           ui::round_radar_filter_tap(nav,product.width,sample->x,sample->y)){
            gestures.cancel();map_gestures.cancel();touch_navigation.reset();consume_wake=true;redraw=true;
            nav.touch_activity(now);
        }
        if(consume_wake){map_gestures.cancel();if(sample&&!sample->pressed)consume_wake=false;}
        else if(clock_consumed){ /* Footer contact belongs only to the shortcut. */ }
        else if(sky_touch){
            gestures.cancel();
            if(auto action=sky_gestures.sample(sample,now,800,sky_navigation)){
                redraw=true;nav.touch_activity(now);touch_navigation.reset();
                if(action->kind==MapGestureKind::drag&&settings.sky_interactive)sky_centre=sky_pan(sky_centre,action->dx,settings.sky_fov,660,4);
                else if(action->kind==MapGestureKind::tap||action->kind==MapGestureKind::double_tap){
                    if(ui::sky_reset_hit(800,action->x,action->y)){sky_centre=settings.sky_bearing;sky_interaction={};}
                    else {ui::View sky{settings,nav,data,now,false,{}};sky.sky_center=sky_centre;const auto id=ui::sky_tap(sky,800,action->x,action->y,sky_interaction);if(!id.empty()){nav.select_marker(id,now,data.traffic.population);nav.page=5;ui::prepare_aircraft_details(data,id);}}
                }else if(action->kind==MapGestureKind::left||action->kind==MapGestureKind::right)nav.interact(action->kind==MapGestureKind::left?Gesture::left:Gesture::right,now,data.traffic.population);
                else if(action->kind==MapGestureKind::up)nav.interact(Gesture::up,now,data.traffic.population);
                else if(action->kind==MapGestureKind::down)nav.interact(Gesture::down,now,data.traffic.population);

            }
        }
        else if(map_touch){
            if(auto action=map_gestures.sample(sample,now,product.width,true)){
                redraw=true;
                if(action->kind==MapGestureKind::left||action->kind==MapGestureKind::right||action->kind==MapGestureKind::up||action->kind==MapGestureKind::down){
                    const auto gesture=action->kind==MapGestureKind::left?Gesture::left:action->kind==MapGestureKind::right?Gesture::right:action->kind==MapGestureKind::up?Gesture::up:Gesture::down;
                    nav.interact(gesture,now,data.traffic.population);map_gestures.cancel();
                }
                else if(action->kind==MapGestureKind::tap||action->kind==MapGestureKind::double_tap){
                    MapFrame projected;projected.viewport=exploration.viewport(product.width);
                    const auto& population=data.radar_population.empty()?data.traffic.population:data.radar_population;
                    auto id=ui::radar_hit(product.width,exploration.radius(),population,action->x,action->y,&projected,nav.radar_filter,&settings.interest,&radar_motion,settings.location);
                    if(action->kind==MapGestureKind::tap&&action->y>=720&&action->y<=775&&action->x>=315&&action->x<=485){nav.interact(action->x<400?Gesture::right:Gesture::left,now,data.traffic.population);}
                    else {
                        if(ui::look_outside_hit(settings,data,now,action->x,action->y))id=data.look_outside->aircraft.icao24;
                        const auto* airport=ui::look_outside_hit(settings,data,now,action->x,action->y)?nullptr:ui::airport_hit(product.width,settings,data,action->x,action->y,&projected);
                        if(airport){airport_details=*airport;airport_page=0;nav.touch_activity(now);}
                        else if(action->kind==MapGestureKind::double_tap){
                            auto selected=std::find_if(population.begin(),population.end(),[&](const auto& p){return p.aircraft.icao24==id;});
                            if(selected!=population.end()&&request_tracking(selected->aircraft,data.tracking)){nav.change_mode(Mode::tracking,now);tracking_near=false;candidate_index=0;}
                        }else if(!id.empty()){
                            nav.select_marker(id,now,population);
                            // Look Outside may be in the home population instead of this view.
                            if(data.look_outside&&id==data.look_outside->aircraft.icao24)nav.select_marker(id,now,data.traffic.population);
                        }
                    }
                }
            }
        }
        else if(auto action=gestures.sample(sample,now,product.width)){
            redraw=true;
            const Aircraft* special_selected=nav.mode==Mode::tracking?(data.tracking.record.last?&*data.tracking.record.last:nullptr):(data.selected_aircraft?&data.selected_aircraft->aircraft:nullptr);
            ui::View route_view{settings,nav,data,now,setup_page,{}};route_view.flight_entry=entering_flight?&flight_entry:nullptr;route_view.special_details=special_details?&*special_details:nullptr;route_view.special_view=&special_view;
            if(device_menu.active()){
                if(!device_menu.touch(*action,settings_port)){
                    nav.close_menu(now);
                    if(device_menu.take_sleep())nav.sleep(now);
                }
            }else if(nav.mode==Mode::airport&&!nav.menu_open&&!nav.night_clock()&&!setup_page&&!entering_flight){
                if(action->gesture==Gesture::long_press)nav.interact(Gesture::long_press,now,{});
                else if(action->gesture==Gesture::left||action->gesture==Gesture::right)nav.step_airport(action->gesture==Gesture::left,now);
                else if(action->gesture==Gesture::tap){
                    const int x=action->x,y=action->y;
                    const auto pages=ui::selected_screen_pages(settings,Mode::airport,800);
                    const int left=400-int(pages.size())*12;
                    if(y>=732&&y<764&&x>=left&&x<left+int(pages.size())*24){nav.page=pages[(x-left)/24];nav.close_menu(now);}
                    else if(nav.page==2&&x>=182&&x<618&&y>=137&&y<202)mini_airport_arrivals=!mini_airport_arrivals;
                    else if(nav.page==1&&mode_airport){
                        route_view.airport_details=mode_airport.get();
                        const auto* selected=ui::airport_map_selection(ui::airport_map_traffic(route_view),mini_airport_aircraft,false);
                        if(selected&&ui::mini_airport_card_hit(x,y)){
                            if(ui::mini_airport_card_close_hit(x,y))mini_airport_aircraft.clear();
                        }else{
                            mini_airport_aircraft=ui::airport_map_aircraft_hit(route_view,x,y,800);
                            airport_runway=mini_airport_aircraft.empty()?ui::airport_map_runway_hit(route_view,800,800,x,y):std::string{};
                            airport_runway_id=mode_airport->id;
                        }
                    }
                }
            }else if((nav.clock_active(now)||clock_exit_contact)&&(nav.night_clock()||!nav.menu_open)){
                if(action->gesture==Gesture::long_press&&!nav.night_clock())nav.interact(Gesture::long_press,now,data.traffic.population);
                else if(action->gesture==Gesture::tap&&clock_exit_contact){
                    bool close=true;
                    if(nav.night_clock()){
                        night_mode.wake(nav,now);
                        close=false;
                    }else if(nav.permanent_clock()){
                        auto changed=settings;changed.clock_permanent=false;
                        if(store.save(changed)){settings=std::move(changed);nav.configure_clock(settings.clock_enabled,settings.clock_duration,false,now);}
                        else {notice="Could not save settings";close=false;}
                    }
                    if(close)nav.dismiss_clock(now);
                    gestures.cancel();map_gestures.cancel();clock_taps.cancel();touch_navigation.reset();
                }else ui::swipe_clock(nav,action->gesture,now,data.traffic.population);
            }
            else if(!setup_page&&!entering_flight&&!nav.menu_open&&nav.mode==Mode::local&&
                round_details.aircraft.kind==ui::DetailKind::route&&!round_details.aircraft_overview&&
                action->gesture==Gesture::tap&&ui::route_track_hit(product.width,round_details.aircraft.aircraft,action->x,action->y,true)&&
                request_tracking(round_details.aircraft.aircraft,data.tracking)){
                round_details={};close_route_overview();notice.clear();
                tracking_near=false;candidate_index=0;nav.change_mode(Mode::tracking,now);
            }
            else if(!setup_page&&!entering_flight&&!nav.menu_open&&round_details.active()){
                auto changed=settings;
                round_details.touch(changed,nav,data,now,action->gesture,action->x,action->y,product.width);
                if(changed.interest.watchlist.size()!=settings.interest.watchlist.size()){
                    if(store.save(changed))settings=std::move(changed);else notice="Could not save settings";
                }
            }
            else if(!setup_page&&!entering_flight&&!nav.menu_open&&action->gesture==Gesture::tap&&nav.mode==Mode::local&&[&]{
                unsigned tab=0;const auto kind=ui::round_aircraft_hit(route_view,product.width,action->x,action->y,tab);
                if(kind!=ui::DetailKind::none&&data.selected_aircraft){round_details.aircraft.open(kind,data.selected_aircraft->aircraft,data,settings,tab);nav.selected_icao24=round_details.aircraft.aircraft.icao24;nav.touch_activity(now);return true;}
                if(ui::round_statistics_hit(round_details,nav,data,product.width,action->x,action->y)){nav.touch_activity(now);return true;}return false;
            }()){}
            else if(airport_details&&!nav.menu_open){
                nav.touch_activity(now);
                const auto pages=ui::airport_pages(*airport_details,product.width,settings.language=="de");
                if(action->gesture==Gesture::tap&&ui::airport_back_hit(product.width,action->x,action->y))airport_details.reset();
                else if(action->gesture==Gesture::tap&&product.width==800&&airport_page==0&&action->y>=630&&action->y<675&&action->x>=200&&action->x<=600)airport_page=pages-1;
                else if(action->gesture==Gesture::tap&&product.width==800&&airport_page==pages-1){ui::View hit{settings,nav,data,now,false,{}};hit.airport_details=&*airport_details;airport_runway=ui::airport_map_runway_hit(hit,800,800,action->x,action->y);airport_runway_id=airport_details->id;}
                else if(action->gesture==Gesture::left||action->gesture==Gesture::up)airport_page=(airport_page+1)%pages;
                else if(action->gesture==Gesture::right||action->gesture==Gesture::down)airport_page=(airport_page+pages-1)%pages;
                else if(action->gesture==Gesture::tap&&ui::page_dots_hit(product.width,action->x,action->y))airport_page=(airport_page+(action->x<int(product.width/2)?pages-1:1))%pages;
            }
            else if(route_details&&!nav.menu_open){
                nav.touch_activity(now);
                if(action->gesture==Gesture::tap&&ui::route_track_hit(product.width,route_details->aircraft,action->x,action->y)&&
                   request_tracking(route_details->aircraft,data.tracking)){
                    route_details.reset();close_route_overview();notice.clear();
                    tracking_near=false;candidate_index=0;nav.change_mode(Mode::tracking,now);
                }
                else if(((action->gesture==Gesture::tap||action->gesture==Gesture::long_press)&&ui::route_back_hit(product.width,action->x,action->y))||action->gesture==Gesture::right){route_details.reset();close_route_overview();}
            }else if(action->gesture==Gesture::tap&&ui::route_link_hit(route_view,product.width,action->x,action->y)){
                nav.selected_icao24=data.selected_icao24;nav.touch_activity(now);
                if(product.width==360)round_details.aircraft.open(ui::DetailKind::route,data.selected_aircraft->aircraft,data,settings);
                else{
                    route_details=RouteOverviewSnapshot{};route_details->aircraft=data.selected_aircraft->aircraft;route_details->route=data.selected_route;route_details->contact=data.selected_contact;
                    show_route_overview(route_details->aircraft,*route_details->route,route_details->contact);
                }
            }else if(!setup_page&&!entering_flight&&!nav.menu_open&&nav.mode==Mode::local&&nav.page==0&&special_selected&&
               (nav.mode!=Mode::tracking||data.tracking.record.candidates.empty())&&
               ui::special_view_touch(special_view,*special_selected,action->gesture,action->x,action->y,product.width)){
                nav.touch_activity(now);
            }else if(special_details&&!nav.menu_open){
                nav.touch_activity(now);
                if(action->gesture==Gesture::tap||action->gesture==Gesture::long_press)special_details.reset();
                else if(action->gesture==Gesture::up||action->gesture==Gesture::left)special_detail_page=std::min(special_detail_page+1,ui::special_detail_pages(*special_details)-1);
                else if(special_detail_page)--special_detail_page;
            }else if(product.width==800&&action->gesture==Gesture::tap&&!setup_page&&!entering_flight&&!nav.menu_open&&nav.mode==Mode::local&&nav.page==0&&
                     settings.interest.special_highlights&&action->y>=238&&action->y<=285){
                const Aircraft* selected=nav.mode==Mode::tracking?(data.tracking.record.last?&*data.tracking.record.last:nullptr):
                    (data.selected_aircraft?&data.selected_aircraft->aircraft:nullptr);
                if(selected&&selected->catalog&&!selected->catalog->special_name.empty()){
                    special_details=*selected;special_detail_page=0;nav.touch_activity(now);
                }else nav.interact(action->gesture,now,data.traffic.population);
            }else if(entering_flight){
                if(action->gesture==Gesture::tap){auto key=ui::keyboard_hit(product.width,action->x,action->y);
                    if(key=='!'){entering_flight=false;if(product.width==800)mini_mode_picker=true;else nav.close_menu(now);notice.clear();}
                    else if(key=='<'){if(!flight_entry.empty())flight_entry.pop_back();notice.clear();}
                    else if(key=='>'){
                        if(request_tracking(flight_entry,data.tracking)){entering_flight=false;candidate_index=0;tracking_near=false;notice.clear();nav.change_mode(Mode::tracking,now);nav.close_menu(now);}
                        else notice="Enter e.g. LX2806";
                    }else if(key&&flight_entry.size()<8){flight_entry+=key;notice.clear();}
                }
            }
            else if(setup_page){if(action->gesture==Gesture::tap||action->gesture==Gesture::long_press){setup_page=false;nav.close_menu(now);}}
            else if(nav.menu_open){
                if(mini_mode_picker){
                    if(action->gesture==Gesture::tap)switch(ui::mini_mode_hit(action->x,action->y)){
                        case 0:
                            mini_mode_picker=false;
                            if(nav.mode==Mode::tracking)stop_tracking();
                            if(nav.mode!=Mode::local)nav.change_mode(Mode::local,now);
                            nav.close_menu(now);break;
                        case 1:
                            mini_mode_picker=false;entering_flight=true;
                            flight_entry=settings.tracking_flight;notice.clear();break;
                        case 2:mini_mode_picker=false;break;
                        default:break;
                    }
                }else if(action->gesture==Gesture::tap){int hit=ui::menu_hit(product.width,action->x,action->y);Settings changed=settings;bool save=false;
                    if(hit==0){
                        if(product.width==800)mini_mode_picker=true;
                        else if(nav.mode==Mode::tracking){stop_tracking();nav.change_mode(Mode::local,now);nav.close_menu(now);}
                        else {entering_flight=true;flight_entry.clear();notice.clear();}
                    }
                    if(hit==1){location_setup=true;setup_page=true;}
                    if(hit==2){changed.radius=settings.radius==Radius::near?Radius::normal:settings.radius==Radius::normal?Radius::far:Radius::near;save=true;}
                    if(hit==3){changed.imperial=!settings.imperial;save=true;}
                    if(hit==4){changed.speed_knots=!settings.speed_knots;save=true;}
                    if(hit==5){changed.brightness=settings.brightness>=100?20:std::min(100u,settings.brightness+20);save=true;}
                    if(hit==6){location_setup=false;setup_page=true;}
                    if(hit==7){changed.auto_rotate=!settings.auto_rotate;save=true;}
                    if(hit==8){location_setup=false;setup_page=true;}
                    if(hit==9){nav.close_menu(now);nav.sleep(now);}
                    if(product.width!=800&&hit==10){changed.radar_prediction=!settings.radar_prediction;save=true;}
                    if(product.width!=800&&hit==11){
                        if(!firmware_prompt.open(settings.language=="de",true)){
                            const auto result=coordinated_firmware_action(R"({"op":"check"})");
                            notice=result.status==200?(settings.language=="de"?"Suche nach Updates …":"Checking for updates …"):
                                (settings.language=="de"?"Bitte erneut versuchen":"Please try again");
                            if(result.status==200){micro_firmware_requested=true;nav.close_menu(now);}
                        }
                    }
                    if(product.width!=800&&hit==12){changed.auto_firmware_checks=!settings.auto_firmware_checks;save=true;}
                    if(product.width!=800&&hit==13){changed.today_over_enabled=!settings.today_over_enabled;save=true;}
                    if(hit==(product.width==800?10:14))nav.close_menu(now);
                    if(save){if(store.save(changed)){settings=std::move(changed);gestures.cancel();notice.clear();}else notice="Could not save settings";}
                }
            }else if(nav.mode==Mode::tracking&&action->gesture!=Gesture::long_press){
                const auto& candidates=data.tracking.record.candidates;
                if(!candidates.empty()&&(action->gesture==Gesture::up||action->gesture==Gesture::down)){
                    candidate_index=(candidate_index+(action->gesture==Gesture::down?1:candidates.size()-1))%candidates.size();
                }else if(!candidates.empty()&&action->gesture==Gesture::tap&&action->y>=int(product.width*0.43)&&action->y<int(product.width*0.79)){
                    choose_tracking(candidates[candidate_index%candidates.size()].icao24);
                }else if(action->gesture==Gesture::tap&&nav.page==1&&ui::tracking_map_mode_hit(product.width,action->x,action->y)>=0){
                    tracking_near=ui::tracking_map_mode_hit(product.width,action->x,action->y)==1;nav.touch_activity(now);
                }else ui::tracking_navigation(nav,data.tracking,product.width,action->gesture,action->x,action->y,now);
            }
            else if(action->gesture==Gesture::tap&&nav.mode==Mode::local&&nav.page==1){
                const auto* airport=ui::look_outside_hit(settings,data,now,action->x,action->y)?nullptr:ui::airport_hit(product.width,settings,data,action->x,action->y);
                if(airport){airport_details=*airport;airport_page=0;nav.touch_activity(now);}
                else ui::select_radar_marker(nav,settings,data,now,action->x,action->y,product.width,&radar_motion);
            }
            else if(product.width!=800&&nav.mode==Mode::local&&nav.page==today_over_page&&
                    (action->gesture==Gesture::tap||action->gesture==Gesture::up||action->gesture==Gesture::down)){
                const auto count=data.today_highlights?data.today_highlights->rows.size():0;
                const bool back=action->gesture==Gesture::down||(action->gesture==Gesture::tap&&action->x<int(product.width)/2);
                if(count)today_highlight_index=(today_highlight_index+(back?count-1:1))%count;
                nav.touch_activity(now);
            }
            else if(product.width!=360&&nav.page==4&&action->gesture==Gesture::tap){nav.touch_activity(now);}
            else if(product.width==360&&action->gesture==Gesture::tap){nav.interact(nav.mode==Mode::local&&nav.page==2?Gesture::tap:Gesture::left,now,data.traffic.population);}
            else if(product.width==360&&(action->gesture==Gesture::up||action->gesture==Gesture::down)){nav.interact(nav.mode==Mode::local&&nav.page==0?action->gesture:(action->gesture==Gesture::up?Gesture::left:Gesture::right),now,data.traffic.population);}
            else nav.interact(action->gesture,now,data.traffic.population);
        }
        if(sample&&!sample->pressed){clock_contact=false;clock_exit_contact=false;if(!clock_taps.pending_tap())touch_navigation.reset();}
    }
    if(airport_details){
        if(!airport_enabled(settings,airport_details->type)||nav.mode!=Mode::local||nav.page!=1||setup_page||entering_flight)airport_details.reset();
        else nav.touch_activity(now);
    }
    if(route_details){
        if(nav.mode!=Mode::local||setup_page||entering_flight){route_details.reset();close_route_overview();}
        else{nav.selected_icao24=route_details->aircraft.icao24;if(!nav.clock_active(now))nav.touch_activity(now);}
    }
    if(special_details){
        if(!settings.interest.special_highlights)special_details.reset();else if(!nav.clock_active(now))nav.touch_activity(now);
    }

    if(round_details.active()){
        if(setup_page||entering_flight||nav.mode!=Mode::local){round_details={};}
        else {nav.touch_activity(now);if(round_details.aircraft.active()&&valid_aircraft_key(round_details.aircraft.aircraft.icao24))nav.selected_icao24=round_details.aircraft.aircraft.icao24;}
    }
    if(round_details.aircraft.kind==ui::DetailKind::route&&data.selected_route){
        const auto& route=*data.selected_route;const auto key=round_details.aircraft.aircraft.icao24+":"+route.origin+":"+route.destination;
        if(key!=round_route_key){show_route_overview(round_details.aircraft.aircraft,route,round_details.aircraft.contact);round_route_key=key;}
    }else if(!round_route_key.empty()){close_route_overview();round_route_key.clear();}
#if defined(PLANESLATE_MINI)
    auto& proximity=health_metrics.proximity;
    const bool showing_proximity=round_details.aircraft.kind==ui::DetailKind::proximity&&
        !round_details.aircraft_overview&&!round_details.description_open&&!nav.menu_open&&
        !nav.clock_active(now)&&!nav.display_sleeping()&&!setup_page&&!entering_flight;
    if(showing_proximity&&!proximity.open){
        const auto opening=proximity.opening+1;
        proximity={};proximity.opening=opening;proximity_opened_at=now;
    }
    proximity.open=showing_proximity;
#endif
    health_metrics.statistics_request=round_details.request();health_metrics.timeline_visible=round_details.timeline_visible();health_metrics.timeline_period=round_details.period;health_metrics.timeline_mode=round_details.history_mode;
    health_metrics.detail_target=round_details.aircraft.active()?std::optional<Aircraft>{round_details.aircraft.aircraft}:std::nullopt;
    if(!airport_details||product.width!=800)health_metrics.airport_target.reset();
    else if(!health_metrics.airport_target||health_metrics.airport_target->id!=airport_details->id)
        health_metrics.airport_target=std::make_shared<Airport>(*airport_details);
    health_metrics.airport_map_visible=health_metrics.airport_target&&
        airport_page+1==ui::airport_pages(*airport_details,800,settings.language=="de");
    if(nav.mode!=Mode::airport||nav.page!=1)mini_airport_aircraft.clear();
    health_metrics.airport_selected_icao24=mini_airport_aircraft;
    health_metrics.weather_target=mode_airport;
    nav.auto_rotate=settings.auto_rotate&&!round_details.active()&&!nav.radar_filter_open;
    for(unsigned i=0;i<3;++i)nav.set_duration(i,(nav.mode==Mode::local?settings.screen_seconds:settings.tracking_screen_seconds)[i]);
    if(nav.mode==Mode::tracking)ui::configure_tracking_navigation(nav,settings,data.tracking);else nav.set_screens(settings.screen_enabled);
    if(settings.mode==applied_mode&&settings.mode!=nav.mode){
        Settings changed=settings;changed.mode=nav.mode;
        if(nav.mode==Mode::tracking)changed.tracking_flight=data.tracking.record.requested;
        if(changed.tracking_flight.size()>8||(!changed.tracking_flight.empty()&&normalize_flight_number(changed.tracking_flight)!=changed.tracking_flight))changed.tracking_flight.clear();
        if(store.save(changed)){settings=std::move(changed);applied_mode=settings.mode;applied_flight=settings.tracking_flight;}
        else notice="Could not save settings";
    }
    const auto display_brightness=night_mode.brightness(settings.brightness);
    board_display().brightness(display_brightness);board_display().sleep(nav.display_sleeping());
    health_metrics.brightness=display_brightness;health_metrics.sleeping=nav.display_sleeping();
    health_metrics.tracking_near=tracking_near;
    health_metrics.night_enabled=settings.night.enabled;health_metrics.night_time_valid=local_time.has_value();
    health_metrics.night_mode=night_mode.behavior();health_metrics.night_scheduled=night_mode.scheduled_behavior();
    publish_health();
    frame_dirty=frame_dirty||redraw;
    // Keep polling touch on full-screen maps. Repaint after the contact ends.
    const bool airport_map_touch=nav.mode==Mode::airport&&nav.page==1&&!nav.menu_open&&!active_clock&&gestures.touching();
    if((map_touch&&map_gestures.touching())||airport_map_touch)return;
    // The server sends bounded chunks on this same task. A full map redraw
    // between every chunk can otherwise stretch a preview beyond its timeout.
    // First frames and actual touch redraws still take priority.
    if((place_search_pending()||setup_response_pending())&&!frame_dirty&&next_frame)return;
    if(nav.display_sleeping()||(!frame_dirty&&now<next_frame)||(frame_dirty&&now<next_interaction_frame))return;
    // Radar navigation is handled on release. Keep polling the contact instead
    // of starting a background composition in the middle of a tap or swipe.
    if(raw_contact&&nav.mode==Mode::local&&nav.page==1&&!nav.menu_open&&!round_details.active())return;
    frame_dirty=false;next_interaction_frame=now+50;
    next_frame=now+(nav.clock_active(now)?3600000:500);
    if(raw_contact&&round_details.active())return;
    read_live_snapshot(data);round_details.refresh(data);
    if(!round_details.active()&&!nav.manual_selection(now)&&data.selected_aircraft)nav.selected_icao24=data.selected_aircraft->aircraft.icao24;
    else if(nav.selected_icao24.empty())nav.reconcile_selection(data.traffic.population);
    if(nav.mode==Mode::local&&nav.manual_selection(now))ui::prepare_aircraft_details(data,nav.selected_icao24);
    if(nav.mode==Mode::tracking&&data.tracking.record.state==TrackingState::idle)nav.change_mode(Mode::local,now);
    if(round_details.aircraft.active()&&valid_aircraft_key(round_details.aircraft.aircraft.icao24)){
        const auto& a=round_details.aircraft.aircraft;
        if(data.selected_icao24!=a.icao24){data.selected_route.reset();data.image=round_details.aircraft.image;data.airline_logo=round_details.aircraft.logo;}
        data.selected_aircraft=PositionedAircraft{a,a.position&&settings.location?distance_km(*settings.location,*a.position):0,a.position&&settings.location?bearing_degrees(*settings.location,*a.position):0};data.selected_icao24=a.icao24;data.selected_contact=round_details.aircraft.contact;
    }
    const auto render_started=micros();ui::Canvas canvas(pixels,product.width);
#if defined(PLANESLATE_MINI)
    if(settings.rain_radar_enabled&&!radar_backdrop_attempted){
        radar_backdrop_attempted=true;
        radar_backdrop=static_cast<std::uint16_t*>(heap_caps_malloc(800*800*2,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    }
    canvas.radar_backdrop=radar_backdrop;
#endif
    ui::View view{settings,nav,data,now,setup_page||settings.ssid.empty()||!settings.location,notice};
    view.utc=utc;view.round_details=&round_details;view.today_highlight_index=today_highlight_index;
    view.sky_center=sky_centre;view.sky_interaction=&sky_interaction;
    const Aircraft* special_selected=nav.mode==Mode::tracking?(data.tracking.record.last?&*data.tracking.record.last:nullptr):(data.selected_aircraft?&data.selected_aircraft->aircraft:nullptr);
    if(special_selected)special_view.reset(special_selected->icao24);
    view.special_view=&special_view;view.airport_details=airport_details?&*airport_details:nullptr;view.airport_page=airport_page;
    if(airport_details&&airport_runway_id==airport_details->id)view.airport_runway=airport_runway;
    if(nav.clock_active(now))view.clock_time=local_time;
    view.clock_animation=&clock_animation;
    view.location_setup=location_setup;
    view.tracking_near=tracking_near;
    view.special_details=special_details?&*special_details:nullptr;view.special_detail_page=special_detail_page;
    if(route_details){
        if(data.route_overview.aircraft.icao24==route_details->aircraft.icao24)*route_details=data.route_overview;
        view.route_details=&*route_details;
    }
    view.exploration=product.width==800?&exploration:nullptr;
    if(nav.mode==Mode::local&&nav.page==1&&!nav.menu_open&&!nav.clock_active(now)&&!view.setup&&
       !entering_flight&&!airport_details&&!route_details&&!special_details&&!round_details.active()){
        ui::update_radar_motion(radar_motion,view,product.width);
        view.radar_motion=&radar_motion;
        if(radar_motion.moving())next_frame=now+ui::RadarMotion::frame_interval;
    }else if(nav.mode==Mode::local&&settings.radar_prediction&&!view.setup)ui::update_radar_motion(radar_motion,view,product.width);
    else radar_motion.clear();
    view.setup_connected=WiFi.status()==WL_CONNECTED&&WiFi.localIP()!=IPAddress(0,0,0,0);
#if defined(PLANESLATE_MINI)
    view.setup_ap=setup_access_point_active();
#else
    view.setup_ap=(WiFi.getMode()&WIFI_AP)!=0;
#endif
    view.setup_target=view.setup_connected?"http://"+std::string(WiFi.localIP().toString().c_str())+"/":"http://192.168.4.1/";
    if(location_setup)view.setup_target+="#location";
    view.flight_entry=entering_flight?&flight_entry:nullptr;view.candidate_index=candidate_index;
    view.mini_mode_picker=mini_mode_picker;
    if(nav.mode==Mode::airport){
        view.airport_details=mode_airport.get();view.weather_airport=mode_airport.get();view.airport_board_arrivals=mini_airport_arrivals;
        view.airport_selected_icao24=mini_airport_aircraft;
        if(mode_airport&&airport_runway_id==mode_airport->id)view.airport_runway=airport_runway;
        if(nav.page==3&&!nav.night_clock()){
            std::tm airport_time{};
            if(mode_airport&&data.weather&&distance_km(data.weather->location,mode_airport->position)<.1&&
               local_device_time(data.weather->timezone,utc,airport_time))view.clock_time=airport_time;
            else if(utc>=1704067200){if(const auto* utc_time=std::gmtime(&utc))view.clock_time=*utc_time;}
        }
    }
    if(device_menu.active()){
        canvas.set_theme(settings);device_menu.render(canvas);
    }else ui::render(canvas,view);
#if defined(PLANESLATE_MICRO)
    {
        static unsigned last_detail=~0u;static Millis next_stack_log=0;
        const auto detail=unsigned(round_details.aircraft.kind);
        if(detail!=last_detail||now>=next_stack_log){
            Serial.printf("[ui-worker] page=%u detail=%u stack_free_min=%u\n",nav.page,detail,unsigned(uxTaskGetStackHighWaterMark(nullptr)));
            last_detail=detail;next_stack_log=now+60000;
        }
    }
#endif
    if(nav.clock_active(now)&&!device_menu.active()){
        static std::string last_clock_style;static Millis next_clock_log=0;
        if(last_clock_style!=settings.clock_style||now>=next_clock_log){
            Serial.printf("[clock] style=%s width=%u valid=%u weekday=%d stack_free_min=%u\n",settings.clock_style.c_str(),product.width,view.clock_time.has_value(),view.clock_time?view.clock_time->tm_wday:-1,uxTaskGetStackHighWaterMark(nullptr));
            last_clock_style=settings.clock_style;next_clock_log=now+60000;
        }
    }
    canvas.rotate(rotation_target,rotation_scratch);
    const bool flushed=board_display().flush(0,0,product.width,product.height,pixels);rendered(render_started,flushed);
    if(view.radar_motion&&micros()-render_started>ui::RadarMotion::frame_interval*1000)
        next_frame=std::max(next_frame,static_cast<Millis>(esp_timer_get_time()/1000)+ui::RadarMotion::frame_interval);
    if(!flushed){ready=false;board_display().sleep(true);}
    else{
        ++frame_sequence;frame_at=now;frame_rotation=rotation_target;
#if defined(PLANESLATE_MINI)
        if(view.radar_motion&&radar_motion.intermediate_frame())++health_metrics.radar_intermediate_frames;
        if(proximity.open&&!view.setup){
            if(const auto* map=ui::mini_proximity_map(view,round_details.aircraft);map&&map->image&&map->loaded){
                const auto elapsed=static_cast<Millis>(esp_timer_get_time()/1000)-proximity_opened_at;
                if(!proximity.first_ms){
                    proximity.first_ms=elapsed;
                    proximity.radar_reused=map==data.radar_map.get();
                }
                proximity.tiles_loaded=map->loaded;
                proximity.tiles_expected=map->expected;
                if(!proximity.complete_ms&&map->loaded==map->expected)proximity.complete_ms=elapsed;
                publish_health();
            }
        }
#endif
    }
}
} // namespace planeslate::esp

#endif
