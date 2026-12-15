#include "planeslate/screen_rotation.hpp"
#include "planeslate/device_settings.hpp"
#include "planeslate/radar_categories.hpp"
#include "planeslate/json_helpers.hpp"
#include "planeslate/special_categories.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <string_view>
#include <utility>

namespace planeslate::ui {
namespace {
constexpr int display=0,radar=1,reception=2,specials=3,airport=4,content=5,network=6,system=7;
struct Labels { const char* en; const char* de; };
constexpr Labels categories[]={
    {"Display & Clock","Anzeige & Uhr"},{"Radar & Maps","Radar & Karten"},
    {"Reception & Data","Empfang & Daten"},{"Watchlist & Specials","Watchlist & Specials"},
    {"Airport & Weather","Flughafen & Wetter"},{"Liveries & Storage","Liveries & Speicher"},
    {"Wi-Fi & WebUI","WLAN & WebUI"},{"System","System"}
};
struct Group { int category; const char* id; Labels name; };
constexpr Group groups[]={
    {display,"rotation",{"Screen Rotation","Bildschirmrotation"}},
    {display,"night",{"Night Mode","Nachtmodus"}},
    {display,"clock",{"Clock","Uhr"}},
    {display,"sky",{"Sky View","Sky View"}},
    {display,"statistics",{"Statistics","Statistik"}},
    {display,"timeline",{"Traffic Timeline","Verkehrsverlauf"}},
    {radar,"airports",{"Airport categories","Flughafenkategorien"}},
    {radar,"altitude",{"Altitude filter","Höhenfilter"}},
    {reception,"sources",{"Flight data sources","Flugdatenquellen"}},
    {reception,"tracking",{"Mode","Betriebsmodus"}},
    {specials,"interests",{"My Interests","Meine Interessen"}},
    {specials,"watchlist",{"My Watchlist","Meine Watchlist"}},
    {specials,"special",{"Special Aircraft","Special Aircraft"}},
    {airport,"location",{"Choose your location","Standort wählen"}},
    {airport,"weather",{"Weather / Current Location","Wetter / Aktueller Standort"}},
    {content,"content",{"Liveries & Catalogs","Liveries & Kataloge"}},
    {network,"wifi",{"Wi-Fi connection","WLAN-Verbindung"}},
    {network,"access",{"Local access","Lokaler Zugriff"}},
    {system,"firmware",{"Firmware","Firmware"}},
    {system,"health",{"System Health","Systemzustand"}}
};
constexpr char radius[]="1|2|5|10|20|25|30|40|50|75|100";
constexpr char source[]="external=External sources~Externe Quellen|only=Own receiver~Eigener Empfänger|hybrid=Hybrid";
struct Field {
    int category;
    std::string_view group;
    const char* key;
    Labels name;
    char type;
    const char* options="";
    double min=0,max=0,step=1;
    int index=-1;
};
constexpr Field fields[]={
    {display,"","brightness",{"Brightness (%)","Helligkeit (%)"},'r',"",0,100,1},
    {display,"","screen_rotation",{"Screen Orientation (°)","Bildschirmausrichtung (°)"},'n',"",0,359.9,0.1},
    {display,"","display_theme",{"Theme","Design"},'e',"dark=Dark~Dunkel|light=Light~Hell"},
    {display,"","imperial",{"Units","Einheiten"},'e',"false=Metric · km, m~Metrisch · km, m|true=Imperial · mi, ft"},
    {display,"","temperature_fahrenheit",{"Temperature","Temperatur"},'e',"false=Celsius · °C|true=Fahrenheit · °F"},
    {display,"","speed_knots",{"Speed","Geschwindigkeit"},'e',"true=Knots · kt~Knoten · kt|false=System units~Systemeinheit"},
    {display,"rotation","auto_rotate",{"Auto Rotate","Automatisch wechseln"},'b'},
    {display,"rotation","screen_enabled",{"Aircraft","Flugzeug"},'b',"",0,0,1,0},
    {display,"rotation","screen_seconds",{"Aircraft (seconds)","Flugzeug (Sekunden)"},'r',"",1,120,1,0},
    {display,"rotation","screen_enabled",{"Radar","Radar"},'b',"",0,0,1,1},
    {display,"rotation","screen_seconds",{"Radar (seconds)","Radar (Sekunden)"},'r',"",1,120,1,1},
    {display,"rotation","screen_enabled",{"Statistics","Statistik"},'b',"",0,0,1,2},
    {display,"rotation","screen_seconds",{"Statistics (seconds)","Statistik (Sekunden)"},'r',"",1,120,1,2},
    {display,"rotation","tracking_screen_enabled",{"Flight","Flug"},'b',"",0,0,1,0},
    {display,"rotation","tracking_screen_seconds",{"Flight (seconds)","Flug (Sekunden)"},'r',"",1,120,1,0},
    {display,"rotation","tracking_screen_enabled",{"Route","Route"},'b',"",0,0,1,1},
    {display,"rotation","tracking_screen_seconds",{"Route (seconds)","Route (Sekunden)"},'r',"",1,120,1,1},
    {display,"rotation","tracking_screen_enabled",{"Destination Weather","Wetter am Ziel"},'b',"",0,0,1,2},
    {display,"rotation","tracking_screen_seconds",{"Destination Weather (seconds)","Wetter am Ziel (Sekunden)"},'r',"",1,120,1,2},
    {display,"rotation","sky_rotate",{"Sky View","Sky View"},'b'},
    {display,"rotation","sky_seconds",{"Sky View (seconds)","Sky View (Sekunden)"},'r',"",1,120},
    {display,"rotation","clock_enabled",{"Clock","Uhr"},'b'},
    {display,"rotation","clock_duration",{"Clock (seconds)","Uhr (Sekunden)"},'r',"",1,120},
    {display,"rotation","weather_rotate",{"Weather","Wetter"},'b'},
    {display,"rotation","weather_screen_seconds",{"Weather (seconds)","Wetter (Sekunden)"},'r',"",1,120},
    {display,"rotation","today_over_enabled",{"Today over …","Heute über …"},'b'},
    {display,"rotation","today_over_seconds",{"Today over … (seconds)","Heute über … (Sekunden)"},'r',"",1,120},
    {display,"night","night_enabled",{"Enable Night Mode","Nachtmodus aktivieren"},'b'},
    {display,"night","night_start",{"Start time","Startzeit"},'h',"",0,0,5},
    {display,"night","night_end",{"End time","Endzeit"},'h',"",0,0,5},
    {display,"night","night_behavior",{"Night behavior","Verhalten nachts"},'e',"dim=Dim display~Display dimmen|sleep=Display sleep~Display aus|clock=Clock only~Nur Uhr"},
    {display,"night","night_brightness",{"Night brightness (%)","Nachthelligkeit (%)"},'r',"",0,100,1},
    {display,"clock","clock_style",{"Clock design","Uhrdesign"},'e',"split-flap=Split-Flap|digital=Digital|analog=Analog"},
    {display,"clock","clock_permanent",{"Permanent clock mode","Uhr dauerhaft anzeigen"},'b'},
    {display,"clock","clock_24h",{"24-hour format","24-Stunden-Format"},'b'},
    {display,"clock","clock_date",{"Show date","Datum anzeigen"},'b'},
    {display,"clock","clock_weekday",{"Show weekday","Wochentag anzeigen"},'b'},
    {display,"clock","clock_seconds",{"Show seconds","Sekunden anzeigen"},'b'},
    {display,"sky","sky_elevation",{"Elevation range","Höhenwinkelbereich"},'e',"10=0–10°|15=0–15°|30=0–30°|60=0–60°|90=0–90°"},
    {display,"sky","sky_bearing",{"Viewing Direction","Blickrichtung"},'r',"",0,359},
    {display,"sky","sky_fov",{"Horizontal Field of View","Horizontales Sichtfeld"},'e',"90=90°|120=120°|180=180°|360=360° overview~360°-Übersicht"},
    {display,"sky","sky_distance_km",{"Maximum distance (km)","Maximale Entfernung (km)"},'n',"",0.5,100},
    {display,"sky","sky_interactive",{"Allow Interactive Panorama","Interaktives Panorama erlauben"},'b'},
    {display,"sky","sky_compass",{"Show compass scale","Kompassskala anzeigen"},'b'},
    {display,"sky","sky_labels",{"Show aircraft labels","Flugzeugbeschriftungen"},'b'},
    {display,"sky","sky_guides",{"Show elevation guides","Höhenlinien anzeigen"},'b'},
    {display,"sky","sky_background",{"Show decorative horizon background","Horizonthintergrund anzeigen"},'b'},
    {display,"sky","observer_elevation_m",{"Observer elevation (m, optional)","Standorthöhe (m, optional)"},'n',"",-500,9000},
    {display,"statistics","exclude_nearest_airport",{"Exclude Nearest Airport","Nächsten Flughafen ausschliessen"},'b'},
    {display,"statistics","statistics_logos_enabled",{"Show Top Airline logo","Logo der Top-Airline anzeigen"},'b'},
    {display,"statistics","statistics_logo_style",{"Top Airline logo","Logo der Top-Airline"},'e',"tail=Tail logo~Hecklogo|standard=Standard airline logo~Standardlogo"},
    {display,"timeline","timeline_period",{"Default period","Standardzeitraum"},'e',"today=Today~Heute|yesterday=Yesterday~Gestern|last24=Last 24 Hours~Letzte 24 Stunden"},
    {display,"timeline","timeline_mode",{"Default chart mode","Standarddiagramm"},'e',"aircraft=Aircraft~Flugzeuge|airlines=Airlines|types=Types~Typen"},
    {display,"timeline","history_days",{"Historical retention (days)","Verlauf speichern (Tage)"},'r',"",1,30},
    {radar,"","map_style",{"Map style","Kartenstil"},'e',"osm=OpenStreetMap|dark-matter=CARTO Dark Matter|positron=CARTO Positron|voyager=CARTO Voyager"},
    {radar,"","carto_api_key",{"CARTO API key","CARTO-API-Schlüssel"},'p',"",0,256},
    {radar,"","$clear_carto",{"Remove saved CARTO key","CARTO-Schlüssel entfernen"},'a'},
    {radar,"","radius_km",{"Home radar radius (km)","Radar-Radius am Standort (km)"},'e',radius},
    {radar,"","radar_symbol_style",{"Radar Symbol Style","Radarsymbole"},'e',"categories=Aircraft silhouettes~Flugzeugsilhouetten|generic=Classic aircraft symbol~Klassisches Flugzeugsymbol"},
    {radar,"","radar_label_mode",{"Aircraft labels","Flugzeugbeschriftung"},'e',"minimal=Minimal|smart=Smart|detailed=Detailed~Detailliert"},
    {radar,"","show_aircraft_labels",{"Show Aircraft Labels","Flugzeugbeschriftungen anzeigen"},'b'},
    {radar,"","show_label_altitude",{"Show Altitude in Labels","Höhe in Beschriftungen anzeigen"},'b'},
    {radar,"","show_radar_rings",{"Show Radar Distance Rings","Radar-Distanzringe anzeigen"},'b'},
    {radar,"","selected_card_expanded",{"Selected Aircraft Card","Karte des ausgewählten Flugzeugs"},'e',"true=Expanded~Erweitert|false=Compact~Kompakt"},
    {radar,"","show_radar_runways",{"Show Runways when Zoomed In","Pisten beim Hineinzoomen anzeigen"},'b'},
    {radar,"","radar_prediction",{"Predict Radar Movement","Radar-Bewegung vorhersagen"},'b'},
    {radar,"","rain_radar_enabled",{"Show Rain Radar","Regenradar anzeigen"},'b'},
    {radar,"","show_airports",{"Show Airport Symbols","Flughafensymbole anzeigen"},'b'},
    {radar,"","show_aircraft_trails",{"Show Aircraft Trails","Flugspuren anzeigen"},'b'},
    {radar,"","altitude_trail_colors",{"Altitude-based Trail Colors","Spurfarbe nach Flughöhe"},'b'},
    {radar,"airports","airport_categories",{"Large airports","Grosse Flughäfen"},'b',"",0,0,1,0},
    {radar,"airports","airport_categories",{"Medium airports","Mittlere Flughäfen"},'b',"",0,0,1,1},
    {radar,"airports","airport_categories",{"Small airfields","Kleine Flugplätze"},'b',"",0,0,1,2},
    {radar,"airports","airport_categories",{"Heliports","Helikopterlandeplätze"},'b',"",0,0,1,3},
    {radar,"airports","airport_categories",{"Seaplane bases","Wasserflugplätze"},'b',"",0,0,1,4},
    {radar,"airports","airport_categories",{"Balloonports","Ballonlandeplätze"},'b',"",0,0,1,5},
    {radar,"airports","airport_categories",{"Closed airports","Geschlossene Flughäfen"},'b',"",0,0,1,6},
    {radar,"altitude","altitude_filter_enabled",{"Enable altitude filter","Höhenfilter aktivieren"},'b'},
    {radar,"altitude","altitude_filter_min_m",{"Minimum altitude (m)","Minimale Flughöhe (m)"},'n',"",-1.0e12,1.0e12},
    {radar,"altitude","altitude_filter_max_m",{"Maximum altitude (m)","Maximale Flughöhe (m)"},'n',"",-1.0e12,1.0e12},
    {reception,"sources","$flight_data",{"Flight data","Flugdaten"},'e',"adsb=ADS-B|flarm=FLARM|both=Both~Beide"},
    {reception,"sources","receiver_mode",{"ADS-B source","ADS-B-Quelle"},'e',source},
    {reception,"sources","receiver_url",{"Receiver JSON address","JSON-Adresse des Empfängers"},'t',"",0,384},
    {reception,"sources","ogn_source",{"FLARM source","FLARM-Quelle"},'e',source},
    {reception,"sources","ogn_protocol",{"Receiver protocol","Empfängerprotokoll"},'e',"flarm_hub=FLARM Hub REST API|nmea_tcp=FLARM NMEA TCP|nmea_udp=FLARM NMEA UDP|ogn_aprs=Local OGN APRS TCP~Lokales OGN APRS TCP"},
    {reception,"sources","ogn_receiver",{"Receiver address or listening port","Empfängeradresse oder Port"},'t',"",0,260},
    {reception,"sources","ogn_radius_km",{"Tracking radius (km)","FLARM-Radius (km)"},'r',"",25,250,25},
    {reception,"sources","ogn_gliders",{"Show gliders","Segelflugzeuge anzeigen"},'b'},
    {reception,"sources","ogn_other",{"Show other FLARM and OGN aircraft","Weitere FLARM- und OGN-Flugzeuge"},'b'},
    {reception,"sources","ogn_merge",{"Combine duplicate targets","Doppelte Ziele zusammenführen"},'b'},
    {reception,"sources","flight_data_prefer_flarm",{"Preferred source","Bevorzugte Quelle"},'e',"false=ADS-B|true=FLARM"},
    {reception,"tracking","mode",{"Mode","Betriebsmodus"},'e',"local=Local~Lokal|tracking=Track a Flight~Flug verfolgen"},
    {reception,"tracking","tracking_flight",{"Flight number","Flugnummer"},'t',"",0,8},
    {reception,"tracking","tracking_radius_km",{"Tracking map radius (km)","Kartenradius zur Flugverfolgung (km)"},'e',radius},
    {reception,"tracking","tracking_show_other_aircraft",{"Show other aircraft","Andere Flugzeuge anzeigen"},'b'},
    {specials,"interests","custom_interests",{"Custom Interests","Eigene Interessen"},'b'},
    {specials,"special","special_enabled",{"Enabled","Aktiviert"},'b'},
    {specials,"special","special_category_mode",{"Categories","Kategorien"},'e',"all=All~Alle|custom=Customize~Anpassen"},
    {specials,"special","show_special_highlights",{"Special Aircraft radar highlights","Special Aircraft im Radar hervorheben"},'b'},
    {airport,"location","$place_search",{"Find a place or airport","Ort oder Flughafen suchen"},'t',"",0,80},
    {airport,"location","location_name",{"Location name","Ortsname"},'t',"",0,160},
    {airport,"location","latitude",{"Latitude","Breitengrad"},'n',"",-90,90},
    {airport,"location","longitude",{"Longitude","Längengrad"},'n',"",-180,180},
    {airport,"location","$zone_search",{"Find a timezone","Zeitzone suchen"},'t',"",0,96},
    {airport,"location","timezone_name",{"Local timezone (IANA)","Lokale Zeitzone (IANA)"},'t',"",0,96},
    {airport,"weather","weather_update_minutes",{"Weather update interval (minutes)","Wetter-Aktualisierung (Minuten)"},'r',"",15,180,1},
    {airport,"weather","weather_hourly",{"Show hourly forecast","Stündliche Prognose anzeigen"},'b'},
    {airport,"weather","weather_sun",{"Show Sun information","Sonneninformationen anzeigen"},'b'},
    {airport,"","weather_api_key",{"Open-Meteo subscription key","Open-Meteo-Aboschlüssel"},'p',"",0,256},
    {airport,"","$clear_weather",{"Remove saved weather key","Wetter-Schlüssel entfernen"},'a'},
    {content,"","missing_reporting",{"Report missing liveries and airlines","Fehlende Liveries und Airlines melden"},'b'},
    {content,"","sd_status",{"SD card","SD-Karte"},'i'},
    {content,"","livery_status",{"Livery library","Livery-Bibliothek"},'i'},
    {content,"content","$content_check",{"Check for updates","Nach Updates suchen"},'a'},
    {content,"content","$content_install",{"Update Liveries & Catalogs","Liveries & Kataloge aktualisieren"},'a'},
    {network,"wifi","$scan",{"Available Wi-Fi networks","Verfügbare WLAN-Netzwerke"},'a'},
    {network,"wifi","ssid",{"Network name","Netzwerkname"},'t',"",0,32},
    {network,"wifi","open_network",{"Open network","Offenes Netzwerk"},'b'},
    {network,"wifi","password",{"Wi-Fi password","WLAN-Passwort"},'p',"",0,64},
    {network,"access","device_name",{"Device name (optional)","Gerätename (optional)"},'t',"",0,36},
    {network,"access","local_webui_url",{"Local WebUI","Lokale WebUI"},'i'},
    {network,"access","nfc_url",{"Permanent NFC URL","Permanente NFC-Adresse"},'i'},
    {network,"access","address",{"IP address","IP-Adresse"},'i'},
    {system,"","language",{"Language / Sprache","Sprache / Language"},'e',"en=English|de=Deutsch"},
    {system,"","$sleep",{"Display sleep","Display ausschalten"},'a'},
    {system,"","$restart",{"Restart device","Gerät neu starten"},'a'},
    {system,"","$reset",{"Factory reset settings","Einstellungen zurücksetzen"},'a'},
    {system,"","version",{"Firmware","Firmware"},'i'},
    {system,"firmware","auto_firmware_checks",{"Check automatically","Automatisch nach Updates suchen"},'b'},
    {system,"firmware","$firmware_check",{"Check for updates","Nach Updates suchen"},'a'},
    {system,"firmware","$firmware_notes",{"Patch notes","Versionshinweise"},'a'},
    {system,"firmware","$firmware_install",{"Install update","Update installieren"},'a'},
    {system,"health","traffic_status",{"Local traffic","Lokaler Flugverkehr"},'i'},
    {system,"health","today_status",{"TODAY storage","Tagesspeicher"},'i'},
    {system,"health","$health_status",{"Refresh status","Status aktualisieren"},'a'},
    {system,"health","$health_audit",{"Run system check","Systemprüfung starten"},'a'}
};
bool transactional(std::string_view group){
    return group=="wifi"||group=="location"||group=="night"||group=="sources"||
        group=="altitude"||group=="tracking"||group=="rotation"||group=="special"||
        group=="interests"||group=="watch";
}
struct Option {std::string value,label;};
std::vector<Option> choices(std::string_view source,bool german) {
    std::vector<Option> out;
    while(!source.empty()){
        const auto end=source.find('|');
        const auto item=source.substr(0,end);
        const auto equal=item.find('=');
        const auto value=item.substr(0,equal);
        const auto text=equal==source.npos?value:item.substr(equal+1);
        const auto translation=text.find('~');
        out.push_back({std::string(value),std::string(german&&translation!=text.npos?text.substr(translation+1):text.substr(0,translation))});
        if(end==source.npos)break;
        source.remove_prefix(end+1);
    }
    return out;
}
std::string scalar(JsonVariantConst value){
    if(value.is<const char*>())return value.as<std::string>();
    if(value.isNull())return {};
    std::string out;
    serializeJson(value,out);
    return out;
}
double unit_factor(const std::string& key,bool imperial){
    if(!imperial)return 1;
    if(key=="sky_distance_km")return 1.609344;
    if(key=="altitude_filter_min_m"||key=="altitude_filter_max_m")return .3048;
    return 1;
}
std::string number_label(double n){
    char text[32];
    std::snprintf(text,sizeof(text),"%.8g",n);
    return text;
}
void set_option(JsonVariant v,const std::string& option){
    if(option=="true"||option=="false")v.set(option=="true");
    else if(!option.empty()&&option.find_first_not_of("0123456789")==std::string::npos)
        v.set(std::strtoul(option.c_str(),nullptr,10));
    else v.set(option);
}
constexpr int mini_x=148,mini_w=504,mini_y=224,mini_step=87,mini_row=76;
constexpr int plus_x=332,plus_w=908,plus_y=162,plus_step=70,plus_row=60;
constexpr auto panel=rgb(16,40,43), danger=rgb(255,106,88);
bool hit(int x,int y,int l,int t,int w,int h){return x>=l&&x<l+w&&y>=t&&y<t+h;}
std::vector<std::string_view> keys(bool uppercase,int symbols) {
    if(symbols==2)return uppercase?std::vector<std::string_view>{"ÄÖÜÉÈÀÇÑ","ÂÊÎÔÛÁÍÓÚ","ÆØÅËÏŸÕÃ","ŠŽ"}:std::vector<std::string_view>{"äöüéèàçñ","âêîôûáíóú","æøåëïÿõã","šžß"};
    if(symbols==1)return {"1234567890","@#$%&*-_+=","/.:!?()[]'","~^{}<>;,\\\""};
    return uppercase?std::vector<std::string_view>{"1234567890","QWERTYUIOP","ASDFGHJKL/","ZXCVBNM.-_"}:
        std::vector<std::string_view>{"1234567890","qwertyuiop","asdfghjkl/","zxcvbnm.-_"};
}
std::vector<std::string_view> glyphs(std::string_view line){
    std::vector<std::string_view> out;
    while(!line.empty()){
        auto size=std::size_t(1);
        while(size<line.size()&&(static_cast<unsigned char>(line[size])&0xc0)==0x80)++size;
        out.push_back(line.substr(0,size));line.remove_prefix(size);
    }
    return out;
}
void remove_last_character(std::string& input){
    if(input.empty())return;
    std::size_t i=input.size()-1;
    while(i>0&&(static_cast<unsigned char>(input[i])&0xc0)==0x80)--i;
    input.erase(i);
}
const Labels special_labels[]={
    {"Special Livery","Sonderlackierung"},{"Historic Aircraft","Historisches Flugzeug"},
    {"Research / Prototype","Forschung / Prototyp"},{"Rare Aircraft","Seltenes Flugzeug"},
    {"Corporate Aircraft","Geschäftsflugzeug"},{"Government Aircraft","Regierungsflugzeug"},{"Military","Militär"}
};
const Labels radar_labels[]={
    {"Standard Airliner","Verkehrsflugzeug"},{"Heavy Airliner","Schweres Verkehrsflugzeug"},
    {"Small Aircraft","Kleinflugzeug"},{"Business Jet","Geschäftsjet"},
    {"Helicopter","Helikopter"},{"Glider","Segelflugzeug"},
    {"Balloon / Airship","Ballon / Luftschiff"},{"Military","Militär"}
};
} // namespace

ArduinoJson::Allocator* DeviceSettingsMenu::allocator(){
    static detail::BudgetAllocator budget(192*1024);
    return &budget;
}
void DeviceSettingsMenu::refresh(const DeviceSettingsPort& port){
    const auto response=port.status();
    if(response.status==200&&!deserializeJson(saved_,response.body)){
        german_=saved_["language"]=="de";
        saved_["open_network"]=saved_["ssid"]!=""&&!saved_["password_saved"].as<bool>();
    }
}
void DeviceSettingsMenu::open(bool plus,const DeviceSettingsPort& port){
    *this=DeviceSettingsMenu{};
    active_=true;plus_=plus;category_=plus?display:-1;
    refresh(port);
}
JsonVariantConst DeviceSettingsMenu::value(const std::string& key,int index) const{
    const auto field=!draft_[key].isUnbound()?draft_[key]:saved_[key];
    return index<0?field:field[index];
}
std::string DeviceSettingsMenu::title() const {
    if(editor_)return editor_->label;
    if(group_=="watch")return tr("Watchlist rule","Watchlist-Regel");
    if(group_=="places")return tr("Choose a place","Ort auswählen");
    if(group_=="zones")return tr("Choose the timezone","Zeitzone auswählen");
    if(group_=="networks")return tr("Available Wi-Fi networks","Verfügbare WLAN-Netzwerke");
    for(const auto& group:groups)if(group.id==group_)return tr(group.name.en,group.name.de);
    if(category_>=0)return tr(categories[category_].en,categories[category_].de);
    return tr("Settings","Einstellungen");
}
std::vector<DeviceSettingsMenu::Row> DeviceSettingsMenu::rows() const {
    std::vector<Row> out;
    auto add=[&](std::string key,std::string name,char type='>'){
        out.push_back({std::move(key),std::move(name),{},type,{}});
    };
    if(category_<0){
        for(int i=0;i<8;++i)add(std::to_string(i),tr(categories[i].en,categories[i].de));
        return out;
    }
    if(group_=="places"||group_=="zones"){
        const bool places=group_=="places";
        add(places?"$place_search":"$zone_search",tr("Search again","Erneut suchen"),'t');
        out.back().max=places?80:96;
        int index=0;
        for(const auto result:results_.as<JsonArrayConst>()){
            add(places?"$place":"$zone",scalar(places?result[0]:result));
            out.back().index=index++;
            if(places)out.back().display=scalar(result[1]);
        }
        return out;
    }
    if(group_=="networks"){
        if(scan_pending_)add("$scan_status",tr("Searching for Wi-Fi networks…","WLAN-Netzwerke werden gesucht …"),'i');
        else add("$scan_again",tr("Search again","Erneut suchen"),'a');
        for(const auto row:networks_.as<JsonArrayConst>()){
            add("$network",row["ssid"].as<std::string>());
            out.back().display=row["secured"].as<bool>()?tr("Secured","Geschützt"):tr("Open","Offen");
            out.back().index=int(row["secured"].as<bool>());
        }
        if(!scan_pending_&&!networks_.size()&&error_.empty())
            add("$scan_status",tr("No networks found","Keine WLAN-Netzwerke gefunden"),'i');
        return out;
    }
    if(group_=="watchlist"){
        add("$watch_new",tr("Add to Watchlist","Zur Watchlist hinzufügen"));
        int index=0;
        for(const auto entry:value("watchlist").as<JsonArrayConst>()){
            add("$watch_edit",entry["label"].as<std::string>());
            out.back().display=entry["key"].as<std::string>();
            out.back().index=index++;
        }
        return out;
    }
    if(group_=="watch"){
        out.push_back({"$watch_kind",tr("Match by","Übereinstimmung nach"),{},'e',"callsign=Callsign~Rufzeichen|registration=Registration~Kennzeichen|airline=Airline|aircraft=Aircraft type~Flugzeugtyp"});
        out.push_back({"$watch_key",tr("Code","Code"),{},'t',"",0,48});
        out.push_back({"$watch_label",tr("Name","Name"),{},'t',"",0,120});
        if(watch_index_>=0)add("$watch_remove",tr("Remove rule","Regel entfernen"),'a');
        return out;
    }

    const bool tracking=value("mode")=="tracking",local=!tracking;
    const bool adsb=value("adsb_enabled").as<bool>(),flarm=value("ogn_enabled").as<bool>();
    const bool weather=value("weather_enabled").as<bool>()&&value("weather_rotate").as<bool>();
    const bool sky=value("sky_enabled").as<bool>()&&value("sky_rotate").as<bool>();
    const bool radar_on=tracking||value("screen_enabled",1).as<bool>();
    for(const auto& field:fields){
        if(field.category!=category_||field.group!=group_)continue;
        const std::string_view key=field.key;
        if(!plus_&&(key=="sky_elevation"||key=="radar_label_mode"||key=="show_aircraft_labels"||
                   key=="show_label_altitude"||key=="show_radar_rings"||key=="selected_card_expanded"||
                   key=="statistics_logo_style"))continue;
        if(plus_&&key=="statistics_logos_enabled")continue;
        if(key=="clock_seconds"&&(plus_||value("clock_style")!="analog"))continue;
        if(group_=="rotation"){
            if(tracking&&key!="auto_rotate"&&key.substr(0,9)!="tracking_")continue;
            if(local&&key.substr(0,9)=="tracking_")continue;
        }
        if(category_==radar&&group_.empty()&&!radar_on&&key!="radius_km")continue;
        if((key=="show_radar_runways"||key=="radar_prediction"||key=="rain_radar_enabled")&&tracking)continue;
        if(key=="altitude_trail_colors"&&!value("show_aircraft_trails").as<bool>())continue;
        if((key=="carto_api_key"||key=="$clear_carto")&&value("map_style")=="osm")continue;
        if(key=="$clear_carto"&&!value("carto_key_active").as<bool>())continue;
        if(key=="$clear_weather"&&!value("weather_key_active").as<bool>())continue;
        if(key=="password"&&value("open_network").as<bool>())continue;
        if(key=="$content_install"||key=="$firmware_install"){if(update_["state"]!="available")continue;}
        if(key=="$firmware_notes"&&(update_["state"]!="available"||
            std::string(update_["patch_notes"][german_?"de":"en"]|"").empty()))continue;
        if(field.group=="tracking"&&key!="mode"&&!tracking)continue;
        if(key=="receiver_mode"&&!adsb)continue;
        if(key=="receiver_url"&&(!adsb||value("receiver_mode")=="external"))continue;
        if(field.group=="sources"&&key.substr(0,4)=="ogn_"&&!flarm)continue;
        if((key=="ogn_protocol"||key=="ogn_receiver")&&value("ogn_source")=="external")continue;
        if((key=="ogn_merge"||key=="flight_data_prefer_flarm")&&(!adsb||!flarm))continue;
        if(key=="flight_data_prefer_flarm"&&!value("ogn_merge").as<bool>())continue;
        if(key=="special_category_mode"&&!value("special_enabled").as<bool>())continue;

        std::string options=field.options;auto input_type=field.type;
        if(plus_&&key=="screen_rotation"){options="0=0°|180=180°";input_type='e';}
        if(plus_&&key=="clock_style")options="split-flap=Split-Flap|digital=Digital";
        std::string label=tr(field.name.en,field.name.de);
        if(unit_factor(field.key,value("imperial").as<bool>())!=1){
            const auto unit=label.find_last_of('(');
            if(unit!=std::string::npos)label.replace(unit,std::string::npos,key=="sky_distance_km"?"(mi)":"(ft)");
        }
        out.push_back({field.key,std::move(label),{},input_type,std::move(options),
                       field.min,field.max,field.step,field.index});
    }
    if(group_.empty()){
        for(const auto& group:groups){
            if(group.category!=category_)continue;
            const std::string_view id=group.id;
            if((id=="clock"&&(!local||!value("clock_enabled").as<bool>()))||
               (id=="sky"&&(!local||!sky))||(id=="statistics"&&(!local||!value("screen_enabled",2).as<bool>()))||
               (id=="timeline"&&!plus_)||(id=="airports"&&(!radar_on||!value("show_airports").as<bool>()))||
               (id=="weather"&&(!local||!weather)))continue;
            add(group.id,tr(group.name.en,group.name.de));
        }
    }
    if(group_=="content"||group_=="firmware"){
        add("$installed_version",tr("Installed version","Installierte Version"),'i');
        out.back().display=scalar(update_["installed_version"]);
        if(!update_["version"].isNull()){
            add("$latest_version",tr("Latest version","Neueste Version"),'i');
            out.back().display=scalar(update_["version"]);
        }
        if(group_=="content")add("$manual_usb",tr("Manual Upload per USB","Manuelle Installation per USB"),'a');
    }
    if(group_=="health"){
        if(health_.size())for(const auto check:health_["audit"]["checks"].as<JsonArrayConst>()){
            add("$health_check",scalar(check["id"]),'i');
            out.back().display=scalar(check["status"]);
        }
    }
    if(group_=="interests"&&value("custom_interests").as<bool>()){
        for(unsigned i=0;i<radar_categories.size();++i)
            out.push_back({"interest_weights",german_?radar_labels[i].de:radar_categories[i].name,{},'r',"",0,100,1,int(i)});
    }
    if(group_=="special"&&value("special_enabled").as<bool>()&&value("special_category_mode")=="custom"){
        for(unsigned i=0;i<special_categories.size();++i)
            out.push_back({"$special_flag",tr(special_labels[i].en,special_labels[i].de),{},'b',"",0,0,1,int(i)});
    }
    return out;
}
std::string DeviceSettingsMenu::display_value(const Row& row) const{
    if(!row.display.empty())return row.display;
    auto current=value(row.key,row.index);
    if(row.key=="$special_flag"){
        const auto id=special_categories[row.index];
        for(const auto flag:value("special_categories").as<JsonArrayConst>())if(flag==id)return tr("On","An");
        return tr("Off","Aus");
    }
    if(row.key=="$flight_data"){
        const bool adsb=value("adsb_enabled").as<bool>(),flarm=value("ogn_enabled").as<bool>();
        return adsb&&flarm?tr("Both","Beide"):(adsb?"ADS-B":"FLARM");
    }
    if(row.key=="$watch_kind")current=watch_entry_["kind"];
    if(row.key=="$watch_key")current=watch_entry_["key"];
    if(row.key=="$watch_label")current=watch_entry_["label"];
    if(row.type=='p'){
        const bool present=!current.isNull()||(row.key=="password"?saved_["password_saved"].as<bool>():
            row.key=="carto_api_key"?saved_["carto_key_active"].as<bool>():saved_["weather_key_active"].as<bool>());
        return present?tr("Saved","Gespeichert"):tr("Empty","Leer");
    }
    if(row.key=="screen_rotation"&&!plus_){char label[24];std::snprintf(label,sizeof(label),"%.1f°",current.as<double>());std::string text=label;if(german_)std::replace(text.begin(),text.end(),'.',',');return text;}
    if(row.type=='b')return current.as<bool>()?tr("On","An"):tr("Off","Aus");
    if(row.type=='>'||row.type=='a')return {};
    const auto factor=unit_factor(row.key,value("imperial").as<bool>());
    auto result=(factor!=1&&current.is<double>())?number_label(current.as<double>()/factor):scalar(current);
    for(const auto& option:choices(row.options,german_))if(option.value==result)return option.label;
    return result.empty()?"—":result;
}

void DeviceSettingsMenu::navigate_back(){
    error_.clear();error_key_.clear();
    if(!confirm_.empty()){confirm_.clear();action_path_.clear();return;}
    if(editor_){editor_.reset();input_.clear();return;}
    if(group_=="networks"){group_="wifi";page_=0;scan_pending_=false;return;}
    if(group_=="zones"||group_=="places"){group_="location";page_=0;search_pending_=false;return;}
    if(group_=="watch"){group_="watchlist";page_=0;watch_entry_.clear();watch_dirty_=false;return;}
    if(!group_.empty()){group_.clear();draft_.clear();page_=parent_page_;return;}
    if(!plus_&&category_>=0){page_=category_/4;category_=-1;return;}
    active_=false;saved_.clear();networks_.clear();
}
void DeviceSettingsMenu::open_editor(const Row& row){
    editor_=row;choice_page_=0;error_.clear();error_key_.clear();symbols_=false;unmasked_=false;
    uppercase_=row.key=="tracking_flight"||row.key=="$watch_key";
    if(row.type=='p')input_.clear();
    else if(row.key=="$watch_key")input_=scalar(watch_entry_["key"]);
    else if(row.key=="$watch_label")input_=scalar(watch_entry_["label"]);
    else{
        const auto previous=value(row.key,row.index);
        const auto factor=unit_factor(row.key,value("imperial").as<bool>());
        input_=(factor!=1&&previous.is<double>())?number_label(previous.as<double>()/factor):scalar(previous);
    }
}
void DeviceSettingsMenu::stage(JsonVariantConst input,const Row& row,JsonDocument& target){
    const auto& key=row.key;
    if(key=="$watch_kind"||key=="$watch_key"||key=="$watch_label"){
        watch_entry_[key.substr(7)].set(input);watch_dirty_=true;
        return;
    }
    if(key=="$flight_data"){
        target["adsb_enabled"]=input!="flarm";target["ogn_enabled"]=input!="adsb";return;
    }
    if(key=="$special_flag"){
        const char* id=special_categories[row.index];
        JsonDocument flags;auto array=flags.to<JsonArray>();
        for(const auto flag:value("special_categories").as<JsonArrayConst>())if(flag!=id)array.add(flag);
        if(input.as<bool>())array.add(id);
        target["special_categories"].set(array);
        return;
    }
    if(key=="interest_weights"){
        std::array<unsigned,8> next{};
        for(unsigned i=0;i<next.size();++i)next[i]=value(key,i).as<unsigned>();
        const unsigned changed=static_cast<unsigned>(row.index),requested=input.as<unsigned>();
        const unsigned other_sum=100-next[changed],available=100-requested;
        const unsigned denominator=other_sum?other_sum:7;
        std::array<unsigned,8> remainders{};
        std::array<unsigned,7> indices{};
        unsigned assigned=requested,position=0;
        for(unsigned i=0;i<next.size();++i){
            if(i==changed)continue;
            const unsigned units=available*(other_sum?next[i]:1);
            next[i]=units/denominator;
            remainders[i]=units%denominator;
            assigned+=next[i];indices[position++]=i;
        }
        std::stable_sort(indices.begin(),indices.end(),[&](unsigned a,unsigned b){return remainders[a]>remainders[b];});
        for(unsigned i=0;i<100-assigned;++i)++next[indices[i]];
        next[changed]=requested;
        auto weights=target[key].to<JsonArray>();for(auto n:next)weights.add(n);
        return;
    }
    if(key=="custom_interests"&&input.as<bool>())target["interest_enabled"]=true;
    if(row.index>=0){
        if(target[key].isUnbound())target[key].set(value(key));
        target[key][row.index].set(input);
    }else target[key].set(input);
    if(key=="special_category_mode"&&input=="custom"&&value("special_categories").size()==0){
        auto flags=target["special_categories"].to<JsonArray>();for(const auto* id:special_categories)flags.add(id);
    }
    if(key=="special_enabled"){
        if(!input.as<bool>())target["special_aircraft_priority"]="off";
        else if(value("special_aircraft_priority")=="off")target["special_aircraft_priority"]="medium";
    }
    if(key=="weather_rotate"&&input.as<bool>())target["weather_enabled"]=true;
    if(key=="sky_rotate"&&input.as<bool>())target["sky_enabled"]=true;
}
bool DeviceSettingsMenu::action(const DeviceSettingsPort& port,const std::string& path,const std::string& body){
    const auto response=port.action(path,body);
    JsonDocument doc;
    deserializeJson(doc,response.body);
    error_=doc["message"]|"";if(error_.empty())error_=doc["error"]|"";
    if(error_.empty()&&path=="/api/health"){
        const auto checks=doc["checks"].as<JsonArrayConst>();
        error_=checks.size()?tr("System check updated","Systemprüfung aktualisiert"):
            tr("System status updated","Systemzustand aktualisiert");
    }
    if(error_.empty()&&response.status>=300)error_=tr("Action failed","Aktion fehlgeschlagen");
    return response.status>=200&&response.status<300;
}
bool DeviceSettingsMenu::commit(JsonDocument& changes,const DeviceSettingsPort& port,const std::string& key){
    if(!changes.size())return true;
    std::string payload;serializeJson(changes,payload);
    error_key_=key;
    if(changes.overflowed()){
        error_=tr("Settings draft is too large.","Der Einstellungsentwurf ist zu gross.");return false;
    }
    if(!action(port,"/api/settings",payload)){
        if(!changes["night_start"].isUnbound()||!changes["night_end"].isUnbound())error_key_="night_end";
        if(!changes["latitude"].isUnbound()||!changes["longitude"].isUnbound())error_key_="timezone_name";
        if(!changes["ssid"].isUnbound())error_key_=error_.find("password")!=std::string::npos?"password":"ssid";
        if(!changes["mode"].isUnbound())error_key_="tracking_flight";
        if(!changes["interest_weights"].isUnbound())error_key_="interest_weights";
        if(!changes["altitude_filter_max_m"].isUnbound())error_key_="altitude_filter_max_m";
        if(!changes["receiver_url"].isUnbound())error_key_="receiver_url";
        if(!changes["ogn_receiver"].isUnbound()&&error_.find("ADS-B")==std::string::npos)error_key_="ogn_receiver";
        if(!changes["watchlist"].isUnbound())error_key_="$watch_key";
        if(!editor_&&!error_key_.empty()){
            const auto visible=rows();
            const auto field=std::find_if(visible.begin(),visible.end(),[&](const Row& row){return row.key==error_key_;});
            if(field!=visible.end()){
                const int index=int(field-visible.begin());
                page_=plus_?std::clamp(index-1,0,std::max(0,int(visible.size())-6)):index/4;
            }
        }
        return false;
    }
    refresh(port);
    error_.clear();error_key_.clear();
    return true;
}
void DeviceSettingsMenu::scan(const DeviceSettingsPort& port,bool start){
    const auto response=port.action("/api/wifi-scan",start?R"({"start":true})":R"({"start":false})");
    JsonDocument doc;deserializeJson(doc,response.body);
    scan_pending_=doc["state"]=="searching"||doc["state"]=="pending"||doc["state"]=="scanning";
    if(!doc["networks"].isNull())networks_.set(doc["networks"]);
    error_=doc["message"]|"";
    if(!scan_pending_&&doc["state"]!="complete"&&error_.empty()){
        error_=doc["error"]|"";
        if(error_.empty())error_=tr("Wi-Fi search could not finish","WLAN-Suche konnte nicht abgeschlossen werden");
    }
}
void DeviceSettingsMenu::select(const Row& row,int x,const DeviceSettingsPort& port){
    error_.clear();error_key_.clear();
    if(category_<0){category_=std::stoi(row.key);page_=0;return;}
    const auto& key=row.key;
    if(row.type=='>'){
        if(key=="$zone"||key=="$place"){
            const auto result=results_[row.index].as<JsonVariantConst>();
            if(key=="$zone")draft_["timezone_name"].set(result);
            else {
                draft_["location_name"].set(result[0]);draft_["latitude"].set(result[2]);draft_["longitude"].set(result[3]);
                if(result[4].is<const char*>()&&result[4]!="")draft_["timezone_name"].set(result[4]);
            }
            group_="location";page_=0;search_pending_=false;return;
        }
        if(key=="$network"){
            draft_["ssid"]=row.label;draft_["open_network"]=row.index==0;draft_.remove("password");
            group_="wifi";page_=0;return;
        }
        if(key=="$watch_new"||key=="$watch_edit"){
            watch_entry_.clear();watch_index_=row.index;watch_dirty_=false;
            if(watch_index_>=0)watch_entry_.set(value("watchlist",watch_index_));
            else {watch_entry_["kind"]="callsign";watch_entry_["key"]="";watch_entry_["label"]="";}
            group_="watch";page_=0;return;
        }
        group_=key;parent_page_=page_;page_=0;
        if(key=="content"||key=="firmware"){
            operation_=key=="content"?"/api/content-update":"/api/firmware-update";
            next_poll_=0;update_.clear();
        }
        return;
    }
    if(row.type=='i')return;
    if(row.type=='a'){
        if(key=="$scan"){group_="networks";page_=0;next_poll_=0;scan(port,true);return;}
        if(key=="$scan_again"){scan(port,true);next_poll_=0;return;}
        if(key=="$watch_remove"){
            confirm_=tr("Remove this Watchlist rule?","Diese Watchlist-Regel entfernen?");
            action_path_="watch-remove";return;
        }
        if(key=="$sleep"){active_=false;action_path_="sleep";return;}
        if(key=="$firmware_notes"){
            if(!port.firmware_notice||!port.firmware_notice())
                error_=tr("Check for updates first","Suche zuerst nach Updates");
            return;
        }
        if(key=="$clear_carto"||key=="$clear_weather"){
            confirm_=tr("Remove the saved key?","Gespeicherten Schlüssel entfernen?");
            action_path_="/api/settings";action_body_=key=="$clear_carto"?R"({"carto_api_key":""})":R"({"weather_api_key":""})";return;
        }
        if(key=="$restart"||key=="$reset"){
            confirm_=key=="$reset"?tr("Clear settings and restart?","Einstellungen löschen und neu starten?"):tr("Restart the device?","Gerät neu starten?");
            action_path_=key=="$reset"?"/api/reset":"/api/restart";
            action_body_=key=="$reset"?R"({"confirm":"RESET"})":"{}";return;
        }
        if(key=="$manual_usb"){
            error_=tr("Connect by USB and open planeslate.com/installer/","Per USB verbinden und planeslate.com/installer/ öffnen");return;
        }
        if(key=="$health_status"||key=="$health_audit"){
            const auto reply=port.action("/api/health",key=="$health_audit"?R"({"op":"audit"})":R"({"op":"status"})");
            if(reply.status!=200||deserializeJson(health_,reply.body))
                error_=tr("System check unavailable","Systemprüfung nicht verfügbar");
            refresh(port);return;
        }
        action_path_=key.find("firmware")!=std::string::npos?"/api/firmware-update":"/api/content-update";
        if(key.find("install")!=std::string::npos){
            confirm_=action_path_=="/api/firmware-update"?tr("Install firmware and restart?","Firmware installieren und neu starten?"):
                tr("Install Liveries & Catalogs?","Liveries & Kataloge installieren?");
            action_body_=R"({"op":"install"})";
        }else {action(port,action_path_,R"({"op":"check"})");next_poll_=0;action_path_.clear();}
        return;
    }
    JsonDocument input;
    if(row.type=='b')input.set(display_value(row)!=tr("On","An"));
    else if(plus_&&row.type=='r'&&x>=plus_x+490){
        const auto current=value(key,row.index).as<double>();
        double next=current;
        if(x<plus_x+545)next-=row.step;
        else if(x>=plus_x+790)next+=row.step;
        else next=row.min+std::round(((x-(plus_x+545))/244.0)*(row.max-row.min)/row.step)*row.step;
        input.set(unsigned(std::clamp(next,row.min,row.max)));
    }else if(plus_&&row.type=='e'&&((x>=plus_x+560&&x<plus_x+625)||(x>=plus_x+834&&x<plus_x+899))&&!choices(row.options,german_).empty()){
        const auto list=choices(row.options,german_);
        const auto it=std::find_if(list.begin(),list.end(),[&](const Option& o){return o.label==display_value(row);});
        const int current=it==list.end()?0:int(it-list.begin());
        const int offset=x<plus_x+630?-1:1;
        set_option(input.to<JsonVariant>(),list[(current+int(list.size())+offset)%list.size()].value);
    }else {open_editor(row);return;}
    JsonDocument update;
    auto& target=transactional(group_)?draft_:update;
    stage(input.as<JsonVariantConst>(),row,target);
    if(!transactional(group_))commit(update,port,key);
}
void DeviceSettingsMenu::finish_input(const DeviceSettingsPort& port){
    if(!editor_)return;
    const auto row=*editor_;
    if(row.key=="$zone_search"||row.key=="$place_search"){
        const bool timezone=row.key=="$zone_search";
        JsonDocument query;query["q"]=input_;
        std::string payload;serializeJson(query,payload);
        const auto reply=port.action(timezone?"/api/device-timezones":"/api/device-places",payload);
        if(reply.status>=300){
            error_=timezone?tr("Enter part of a timezone name.","Teil einer Zeitzone eingeben."):
                tr("Enter at least two characters.","Mindestens zwei Zeichen eingeben.");
            return;
        }
        editor_.reset();input_.clear();results_.clear();page_=0;
        group_=timezone?"zones":"places";
        search_pending_=reply.status==202;next_poll_=0;
        if(!search_pending_){
            deserializeJson(results_,reply.body);
            if(!results_.size())error_=tr("No matches","Keine Treffer");
        }else error_=tr("Searching…","Suche läuft …");
        return;
    }
    JsonDocument input;
    if(row.type=='e')set_option(input.to<JsonVariant>(),input_);
    else if(row.type=='n'||row.type=='r'){
        if(row.key=="screen_rotation")std::replace(input_.begin(),input_.end(),',','.');
        char* end=nullptr;
        const double number=std::strtod(input_.c_str(),&end)*unit_factor(row.key,value("imperial").as<bool>());
        if(input_.empty()&&row.key=="observer_elevation_m")input.set(nullptr);
        else if(input_.empty()||!end||*end||!std::isfinite(number)||number<row.min||number>row.max){
            error_=tr("Enter a value within the allowed range.","Wert im zulässigen Bereich eingeben.");return;
        }else if(row.key=="screen_rotation"&&!valid_screen_rotation(number)){error_=tr("Use 0.0 to 359.9 degrees, one decimal place.","0,0 bis 359,9 Grad mit einer Nachkommastelle eingeben.");return;}
        else if(row.type=='r')input.set(unsigned(number));
        else input.set(number);
    }else if(row.type=='p'&&input_.empty()){
        editor_.reset();return;
    }else {
        if(row.key=="tracking_flight")input_=normalize_flight_number(input_);
        if(row.key=="$watch_key"){
            for(char& c:input_)if(c>='a'&&c<='z')c=char(c-'a'+'A');
            if(watch_entry_["kind"]=="registration")
                input_.erase(std::remove(input_.begin(),input_.end(),'-'),input_.end());
        }
        input.set(input_);
    }
    JsonDocument update;
    auto& target=transactional(group_)?draft_:update;
    stage(input.as<JsonVariantConst>(),row,target);
    if(transactional(group_)||commit(update,port,row.key)){
        editor_.reset();input_.clear();error_.clear();
    }
}

bool DeviceSettingsMenu::tick(Millis now,const DeviceSettingsPort& port){
    if(!active_||now<next_poll_)return false;
    if(group_=="networks"&&scan_pending_){
        next_poll_=now+600;scan(port,false);return true;
    }
    if(group_=="places"&&search_pending_){
        next_poll_=now+600;
        const auto result=port.action("/api/device-places",R"({"op":"status"})");
        if(result.status==202)return false;
        search_pending_=false;
        if(result.status!=200||deserializeJson(results_,result.body))error_=tr("Place search unavailable","Ortssuche nicht verfügbar");
        else error_=results_.size()?std::string{}:tr("No matches","Keine Treffer");
        return true;
    }
    if((group_=="content"||group_=="firmware")&&!operation_.empty()){
        next_poll_=now+2000;
        const auto reply=port.action(operation_,R"({"op":"status"})");
        if(reply.status!=200)return false;
        const auto previous=scalar(update_["state"]);
        const auto message=scalar(update_["message"]);
        if(deserializeJson(update_,reply.body))return false;
        return previous!=scalar(update_["state"])||message!=scalar(update_["message"]);
    }
    return false;
}

bool DeviceSettingsMenu::touch(const TouchAction& touch,const DeviceSettingsPort& port){
    if(!active_)return false;
    const auto [gesture,x,y]=touch;
    const int left=plus_?plus_x:mini_x,width=plus_?plus_w:mini_w;
    const int top=plus_?plus_y:mini_y,step=plus_?plus_step:mini_step;
    const int count=plus_?6:4,foot=plus_?632:608;
    const auto back_hit=plus_?(!group_.empty()||editor_||!confirm_.empty())&&hit(x,y,332,82,120,56):hit(x,y,188,104,150,50);
    const auto finish_hit=plus_?hit(x,y,1056,foot,184,56):hit(x,y,455,foot,173,54);
    if(gesture==Gesture::tap&&plus_&&hit(x,y,1100,32,140,53)){
        if(!draft_.size()&&!watch_dirty_&&!editor_){active_=false;saved_.clear();return false;}
        confirm_=tr("Discard changes and close?","Änderungen verwerfen und schliessen?");
        action_path_="close";return true;
    }
    if(!confirm_.empty()){
        if(gesture!=Gesture::tap)return true;
        if(back_hit||hit(x,y,left+22,foot,width/2-30,55)){navigate_back();return true;}
        if(!finish_hit)return true;
        auto path=std::move(action_path_),body=std::move(action_body_);
        confirm_.clear();action_path_.clear();
        if(path=="close"){active_=false;saved_.clear();draft_.clear();watch_entry_.clear();return false;}
        if(path=="wifi"){
            if(commit(draft_,port,"ssid")){draft_.clear();navigate_back();}
        }else if(path=="watch-remove"){
            JsonDocument patch(allocator());patch["watchlist"].set(value("watchlist"));
            patch["watchlist"].remove(watch_index_);
            if(commit(patch,port,"$watch_key"))navigate_back();
        }else if(action(port,path,body)){next_poll_=0;refresh(port);}
        return active_;
    }
    if(editor_){
        const auto row=*editor_;
        if(back_hit&&gesture==Gesture::tap){navigate_back();return true;}
        if(row.type=='e'){
            const auto list=choices(row.options,german_);
            const int pages=std::max(1,(int(list.size())+count-1)/count);
            if(gesture==Gesture::up||gesture==Gesture::left)choice_page_=std::min(choice_page_+1,pages-1);
            if(gesture==Gesture::down||gesture==Gesture::right)choice_page_=std::max(choice_page_-1,0);
            if(gesture!=Gesture::tap)return true;
            if(hit(x,y,left+24,foot,92,54))choice_page_=std::max(0,choice_page_-1);
            else if(hit(x,y,left+width-116,foot,92,54))choice_page_=std::min(pages-1,choice_page_+1);
            else if(hit(x,y,left,top,width,count*step)){
                const int i=choice_page_*count+(y-top)/step;
                if(i<int(list.size())){input_=list[i].value;finish_input(port);}
            }
            return true;
        }
        if(gesture!=Gesture::tap)return true;
        if(finish_hit){finish_input(port);return true;}
        if(row.type=='r'||row.type=='h'){
            int number=std::atoi(input_.c_str());
            if(row.type=='h'&&input_.size()==5)number=std::atoi(input_.c_str())*60+std::atoi(input_.c_str()+3);
            if(y>=307&&y<370&&x>=left+28&&x<left+width-28){
                if(row.type=='r')number=int(row.min+std::round((x-left-28.0)/(width-56)*(row.max-row.min)/row.step)*row.step);
                else return true;
            }else if(y>=405&&y<482&&x>=left+12&&x<left+width-12){
                const int segment=std::clamp(int((x-left-12.0)/(width-24)*4),0,3);
                const int steps[]={-10,-1,1,10};
                number+=steps[segment]*(row.type=='h'?(segment==0||segment==3?6:1):row.step);
            }else return true;
            if(row.type=='h'){
                number=(number+1440)%1440;
                char time[8];std::snprintf(time,sizeof(time),"%02d:%02d",number/60,number%60);input_=time;
            }else input_=std::to_string(int(std::clamp(double(number),row.min,row.max)));
            return true;
        }
        const int keyboard_x=plus_?left+16:133,keyboard_top=plus_?278:268;
        const int key_width=plus_?86:53,key_height=plus_?62:54;
        if(hit(x,y,keyboard_x,keyboard_top,key_width*10,key_height*4)){
            const auto bank=keys(uppercase_,symbols_);
            const auto line=glyphs(bank[(y-keyboard_top)/key_height]);const unsigned col=(x-keyboard_x)/key_width;
            if(col<line.size() && input_.size()+line[col].size()<=std::size_t(row.type=='n'?24:row.max))input_+=line[col];
        }else if(hit(x,y,keyboard_x,keyboard_top+4*key_height,key_width*10,key_height)){
            const auto button=(x-keyboard_x)/(2*key_width);
            if(button==0)uppercase_=!uppercase_;
            if(button==1)symbols_=(symbols_+1)%3;
            if(button==2&&input_.size()<std::size_t(row.type=='n'?24:row.max))input_+=' ';
            if(button==3)remove_last_character(input_);
            if(button==4){if(row.type=='p')unmasked_=!unmasked_;else input_.clear();}
        }
        error_.clear();return true;
    }
    if(gesture==Gesture::tap&&(back_hit||(plus_&&transactional(group_)&&hit(x,y,plus_x+518,foot,164,54)))){navigate_back();return active_;}
    if(plus_&&gesture==Gesture::tap&&hit(x,y,36,126,260,8*62)){
        if(draft_.size()||watch_dirty_){error_=tr("Save or cancel the open changes first.","Offene Änderungen zuerst speichern oder abbrechen.");return true;}
        category_=(y-126)/62;group_.clear();page_=0;error_.clear();return true;
    }
    const auto list=rows();
    const int pages=std::max(1,(int(list.size())+count-1)/count);
    const int maximum=plus_?std::max(0,int(list.size())-count):pages-1;
    if(gesture==Gesture::up||gesture==Gesture::left)page_=std::min(page_+(plus_?2:1),maximum);
    if(gesture==Gesture::down||gesture==Gesture::right)page_=std::max(page_-(plus_?2:1),0);
    if(gesture!=Gesture::tap)return true;
    if(transactional(group_)&&finish_hit){
        if(group_=="watch"){
            if(!watch_dirty_){navigate_back();return true;}
            auto label=watch_entry_["label"].as<std::string>();
            if(label.empty())watch_entry_["label"]=watch_entry_["key"].as<std::string>();
            JsonDocument patch(allocator());patch["watchlist"].set(value("watchlist"));
            if(watch_index_>=0)patch["watchlist"][watch_index_].set(watch_entry_.as<JsonObjectConst>());
            else patch["watchlist"].as<JsonArray>().add(watch_entry_.as<JsonObjectConst>());
            if(commit(patch,port,"$watch_key"))navigate_back();
        }else if(group_=="wifi"&&draft_.size()){
            if(draft_["ssid"].isUnbound())draft_["ssid"].set(saved_["ssid"]);
            if(draft_["open_network"].isUnbound())draft_["open_network"].set(saved_["open_network"]);
            confirm_=tr("Switch to this Wi-Fi network?","Zu diesem WLAN wechseln?");
            action_path_="wifi";
        }else{
            if(group_=="location"&&draft_.size())for(const auto* field:{"location_name","latitude","longitude","timezone_name"})
                if(draft_[field].isUnbound())draft_[field].set(saved_[field]);
            if(commit(draft_,port)){draft_.clear();navigate_back();}
        }
        return true;
    }
    const int previous=plus_?plus_x+25:180,next=plus_?plus_x+255:364;
    if(hit(x,y,previous,foot,82,54)){page_=std::max(0,page_-(plus_?count:1));return true;}
    if(hit(x,y,next,foot,82,54)){page_=std::min(maximum,page_+(plus_?count:1));return true;}
    page_=std::min(page_,maximum);
    if(hit(x,y,left,top,width,count*step)){
        const int i=(plus_?page_:page_*count)+(y-top)/step;
        if(i<int(list.size())&&(y-top)%step<(plus_?plus_row:mini_row))select(list[i],x,port);
    }
    return active_;
}

void DeviceSettingsMenu::render(Canvas& c) const{
    c.clear(background);
    c.german=german_;
    const int left=plus_?plus_x:mini_x,width=plus_?plus_w:mini_w,top=plus_?plus_y:mini_y;
    const int step=plus_?plus_step:mini_step,row_height=plus_?plus_row:mini_row,count=plus_?6:4;
    const int foot=plus_?632:608;
    const int cx=left+width/2;
    const auto button=[&](int x,int y,int w,int h,const std::string& label,bool primary=false,bool enabled=true){
        c.rect(x,y,w,h,primary?accent:panel);
        c.text(x+w/2,y+h/2-11,label,1,primary?background:enabled?white:muted,w-16);
    };
    if(plus_){
        c.text(36,47,tr("Settings","Einstellungen"),2,white,380,false);
        c.line(36,103,296,103,grid);
        for(int i=0;i<8;++i){
            const int y=126+i*62;
            if(i==category_){c.rect(36,y,260,52,panel);c.rect(36,y,4,52,accent);}
            c.text(51,y+15,tr(categories[i].en,categories[i].de),1,i==category_?accent:muted,234,false);
        }
        c.line(309,112,309,679,grid);
        button(1100,32,140,53,tr("Close","Schliessen"));
        if(!group_.empty()||editor_||!confirm_.empty())button(332,82,120,56,"< "+tr("Back","Zurück"));
        c.text(plus_x+145,94,title(),2,white,plus_w-146,false);
        c.line(plus_x,148,plus_x+plus_w,148,grid);
    }else{
        button(188,104,150,50,(editor_||transactional(group_))?tr("Cancel","Abbrechen"):"< "+tr("Back","Zurück"));
        c.text(400,175,title(),2,white,520);
    }
    if(!confirm_.empty()){
        c.rect(left,260,width,206,panel);
        c.text(cx,323,confirm_,1,white,width-44);
        if(action_path_=="wifi")c.text(cx,373,scalar(value("ssid")),1,accent,width-44);
        button(left+22,foot,width/2-30,55,tr("Cancel","Abbrechen"));
        button(plus_?1056:455,foot,plus_?184:173,54,tr("Confirm","Bestätigen"),true);
        return;
    }
    const auto page_controls=[&](int page,int pages,bool editor){
        const int previous=editor?left+24:plus_?plus_x+25:180;
        const int next=editor?left+width-116:plus_?plus_x+255:364;
        const int text=(previous+82+next)/2;
        if(pages<=1&&!editor)return;
        button(previous,foot,82,54,"<",false,page>0);
        button(next,foot,82,54,">",false,page+1<pages);
        c.text(text,foot+19,std::to_string(page+1)+" / "+std::to_string(pages),0,white,next-previous-86);
    };
    const auto draw_error=[&](){
        if(!error_.empty())c.text(cx,plus_?697:676,error_,0,danger,plus_?width-10:410);
        else if((group_=="content"||group_=="firmware")&&update_["message"].is<const char*>())
            c.text(cx,plus_?698:680,scalar(update_["message"]),0,muted,plus_?width-10:410);
    };
    if(editor_){
        const auto& row=*editor_;
        if(row.type=='e'){
            const auto list=choices(row.options,german_);
            const int pages=std::max(1,(int(list.size())+count-1)/count);
            for(int offset=0;offset<count;++offset){
                const auto index=choice_page_*count+offset;if(index>=int(list.size()))break;
                const auto& option=list[index];
                button(left,top+offset*step,width,row_height,option.label,option.label==display_value(row));
            }
            page_controls(choice_page_,pages,true);
        }else if(row.type=='r'||row.type=='h'){
            c.text(cx,258,input_,2,accent,width-28);
            if(row.type=='r'){
                const double fraction=std::clamp((std::atof(input_.c_str())-row.min)/(row.max-row.min),0.0,1.0);
                c.rect(left+28,334,width-56,8,grid);
                const int handle=int((width-56)*fraction);
                c.rect(left+28,334,handle,8,accent);
                c.circle(left+28+handle,338,12,accent,true);
            }
            const char* controls[]={"-10","-1","+1","+10"};
            for(int i=0;i<4;++i){
                const bool time=row.type=='h';
                const auto label=time?(i==0?"- 30 min":i==1?"- 1 min":i==2?"+ 1 min":"+ 30 min"):
                    row.step==1?controls[i]:((i<2?"-":"+")+std::to_string(int(row.step*(i==0||i==3?10:1))));
                button(left+12+i*(width-24)/4,405,(width-24)/4-6,74,label);
            }
            button(plus_?1056:455,foot,plus_?184:173,54,transactional(group_)?tr("Done","Übernehmen"):tr("Save","Speichern"),true);
        }else{
            std::string text=row.type=='p'&&!unmasked_?std::string(glyphs(input_).size(),'*'):input_;
            while(text.size()>1&&c.text_width(text+"|",1)>width-35)text.erase(0,glyphs(text).front().size());
            c.rect(left,plus_?186:222,width,42,panel);
            c.text(left+12,plus_?196:231,text+"|",1,white,width-24,false);
            const int keyboard_x=plus_?left+16:133,keyboard_top=plus_?278:268;
            const int key_width=plus_?86:53,key_height=plus_?62:54;
            const auto bank=keys(uppercase_,symbols_);
            for(unsigned r=0;r<bank.size();++r){
                const auto line=glyphs(bank[r]);
                for(unsigned i=0;i<line.size();++i)button(keyboard_x+i*key_width,keyboard_top+r*key_height,
                    key_width-4,key_height-4,std::string(line[i]));
            }
            const std::string extra[]={"Aa",symbols_==1?"ÄÖ":symbols_==2?"ABC":"#!",tr("Space","Leer"),"<",row.type=='p'?
                (unmasked_?tr("Hide","Verbergen"):tr("Show","Zeigen")):tr("Clear","Leeren")};
            for(int i=0;i<5;++i)button(keyboard_x+i*2*key_width,keyboard_top+4*key_height,2*key_width-4,key_height-4,extra[i]);
            button(plus_?1056:455,foot,plus_?184:173,54,transactional(group_)?tr("Done","Übernehmen"):tr("Save","Speichern"),true);
        }
        draw_error();return;
    }
    const auto list=rows();
    const int pages=std::max(1,(int(list.size())+count-1)/count);
    const int page=std::min(page_,plus_?std::max(0,int(list.size())-count):pages-1);
    for(int offset=0;offset<count;++offset){
        const auto index=(plus_?page:page*count)+offset;if(index>=int(list.size()))break;
        const auto& row=list[index];
        const int y=top+offset*step;
        const auto value_text=display_value(row);
        const bool field_error=!error_.empty()&&row.key==error_key_;
        const auto ink=field_error?danger:row.key=="$scan_status"&&scan_pending_?accent:white;
        c.rect(left,y,width,row_height,panel);
        if(field_error)c.rect(left,y,3,row_height,danger);
        if(plus_){
            c.text(left+16,y+(field_error?8:18),row.label,1,ink,440,false);
            if(field_error)c.text(left+16,y+36,error_,0,danger,430,false);
            if(row.type=='b'){
                const bool on=value_text==tr("On","An");
                c.rect(left+width-100,y+17,65,24,on?accent:grid);
                c.circle(left+width-(on?48:87),y+29,10,on?background:white,true);
            }else if(row.type=='r'){
                const auto fraction=std::clamp((value(row.key,row.index).as<double>()-row.min)/(row.max-row.min),0.0,1.0);
                c.text(left+460,y+20,value_text,0,accent,72);
                button(left+491,y+7,49,row_height-14,"-");
                c.rect(left+545,y+28,240,5,grid);
                c.rect(left+545,y+28,int(240*fraction),5,accent);
                c.circle(left+545+int(240*fraction),y+30,8,accent,true);
                button(left+790,y+7,58,row_height-14,"+");
            }else if(row.type=='e'){
                button(left+560,y+7,65,row_height-14,"<");
                c.text(left+731,y+20,value_text,0,accent,194);
                button(left+834,y+7,65,row_height-14,">");
            }else{
                c.text(left+465,y+20,value_text,0,muted,393,false);
                if(row.type!='i')c.text(left+width-27,y+18,">",1,accent,24);
            }
        }else {
            c.text(left+17,y+(value_text.empty()?25:12),row.label,1,ink,width-76,false);
            if(field_error||!value_text.empty())c.text(left+17,y+45,field_error?error_:value_text,0,
                field_error?danger:row.type=='b'?accent:muted,width-76,false);
            if(row.type!='i'&&row.type!='b')c.text(left+width-29,y+25,">",1,accent,25);
            if(row.type=='b'){
                const bool on=value_text==tr("On","An");
                c.rect(left+width-63,y+29,45,16,on?accent:grid);
                c.circle(left+width-(on?29:52),y+37,7,on?background:white,true);
            }
        }
    }
    if(plus_&&int(list.size())>count){
        button(plus_x+25,foot,82,54,"<",false,page>0);
        button(plus_x+255,foot,82,54,">",false,page+count<int(list.size()));
        c.text(plus_x+180,foot+20,std::to_string(page+1)+"–"+std::to_string(page+count)+
            " / "+std::to_string(list.size()),0,white,130);
        c.rect(left+width+10,top,4,step*count-10,grid);
        c.rect(left+width+10,top+page*(step*count-10)/int(list.size()),4,(step*count-10)*count/int(list.size()),accent);
    }else page_controls(page,pages,false);
    if(transactional(group_)){
        if(plus_)button(plus_x+518,foot,164,54,tr("Cancel","Abbrechen"));
        button(plus_?1056:455,foot,plus_?184:173,54,tr("Save","Speichern"),true);
    }
    draw_error();
}
bool offline_settings_hit(bool plus,int x,int y) {
    return plus?hit(x,y,1140,32,100,54):hit(x,y,565,102,73,54);
}
void render_offline_settings_entry(Canvas& c,bool german){
    const bool plus=c.width==1280;
    const int x=plus?1140:565,y=plus?32:102,w=plus?100:73,h=54;
    c.rect(x,y,w,h,panel);
    for(int i=-1;i<=1;++i)c.circle(x+w/2+13*i,y+h/2,3,white,true);
    (void)german;
}
} // namespace planeslate::ui
