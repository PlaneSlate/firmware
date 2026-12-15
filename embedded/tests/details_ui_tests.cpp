#include "planeslate/plus_ui.hpp"
#include "planeslate/round_details.hpp"
#include "planeslate/directory_files.hpp"
#include <ArduinoJson.h>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <cmath>
using namespace planeslate;
unsigned checks=0;
#define CHECK(x) do{++checks;if(!(x)){std::cerr<<"Failed line "<<__LINE__<<": "<<#x<<'\n';std::exit(1);}}while(false)
void save(const std::string& path,const ui::Canvas& c){std::ofstream file(path,std::ios::binary);file<<"P6\n"<<c.width<<' '<<c.height<<"\n255\n";for(unsigned i=0;i<c.width*c.height;++i){const auto p=c.pixels[i];const unsigned char color[]={static_cast<unsigned char>(((p>>11)&31)*255/31),static_cast<unsigned char>(((p>>5)&63)*255/63),static_cast<unsigned char>((p&31)*255/31)};file.write(reinterpret_cast<const char*>(color),3);}}
#include "aircraft_detail_ui_cases.hpp"
#include "round_detail_cases.hpp"
void aircraft_source_label_cases(){
    Aircraft aircraft;
    CHECK(std::string_view(ui::aircraft_source_label(aircraft)).empty());
    aircraft.position_source=AircraftSource::external;
    CHECK(std::string_view(ui::aircraft_source_label(aircraft))=="ADS-B");
    aircraft.position_source=AircraftSource::own_receiver;
    CHECK(std::string_view(ui::aircraft_source_label(aircraft))=="ADS-B");
    CHECK(std::string_view(ui::aircraft_source_label(aircraft,false,true))=="ADS-B · Own receiver");
    aircraft.ogn_position_utc=123;
    CHECK(std::string_view(ui::aircraft_source_label(aircraft))=="ADS-B + OGN");
    aircraft.position_source=AircraftSource::ogn;
    CHECK(std::string_view(ui::aircraft_source_label(aircraft))=="OGN");
    aircraft.adsb_observed_at=42;
    CHECK(std::string_view(ui::aircraft_source_label(aircraft))=="ADS-B + OGN");
}
void alliance_cases(const std::string& output){
    DirectoryFiles package(output+"/fixture-alliances");
    CatalogLibrary catalog(package);
    DirectoryFiles legacy(output+"/fixture-detail-legacy");
    CHECK(!CatalogLibrary(legacy).alliance_for("SWR",ServiceRole::passenger));
    CHECK(!catalog.alliance_for("BAD",ServiceRole::passenger));
    const auto alliance=catalog.alliance_for("SRA",ServiceRole::passenger);
    CHECK(alliance&&alliance->id=="atlas"&&alliance->logo&&alliance->members.size()==9);
    CHECK(catalog.alliance_for("DNE",ServiceRole::passenger)==alliance);
    Settings settings;settings.display_theme="light";
    Navigation nav;
    Aircraft aircraft;aircraft.icao24="abc000";aircraft.callsign="SRA421";aircraft.type_icao="A320";
    auto identity=std::make_shared<CatalogIdentity>();
    identity->airline_id="SRA";identity->airline_name="Swiss Regional";identity->airline_icao="SRA";
    identity->role=ServiceRole::passenger;identity->flight_airline_name="Operating partner";aircraft.catalog=identity;
    LiveSnapshot live;live.alliance=alliance;live.alliance_airline=identity->airline_id;live.alliance_role=identity->role;
    live.selected_aircraft=PositionedAircraft{aircraft,4.2,3};live.selected_icao24=aircraft.icao24;
    live.detail_catalog=std::make_shared<DetailCatalog>(load_detail_catalog(catalog,aircraft));
    CHECK(ui::displayed_alliance(live,aircraft)==alliance.get());
    auto unverified=std::make_shared<CatalogIdentity>(*identity);unverified->airline_unverified=true;
    Aircraft unresolved=aircraft;unresolved.catalog=unverified;
    CHECK(!ui::displayed_alliance(live,unresolved));
    ui::View view{settings,nav,live,1000,false,{}};
    std::vector<std::uint16_t> pixels(1280*720);
    ui::Canvas mini(pixels.data(),800),plus(pixels.data(),1280,720);
    ui::RoundDetails round;ui::PlusControls controls;
    round.aircraft.open(ui::DetailKind::airline,aircraft,live,settings);view.round_details=&round;
    ui::render(mini,view);save(output+"/mini-airline-alliance.ppm",mini);
    round.touch(settings,nav,live,1200,Gesture::tap,400,320,800);
    CHECK(round.aircraft.kind==ui::DetailKind::alliance);
    settings.language="de";
    ui::render(mini,view);save(output+"/mini-alliance-detail.ppm",mini);
    round.touch(settings,nav,live,1200,Gesture::tap,480,685,800);
    CHECK(round.aircraft.alliance_url==alliance->wikipedia_en);
    round.touch(settings,nav,live,1200,Gesture::tap,190,134,800);
    CHECK(round.aircraft.alliance_url.empty()&&round.aircraft.kind==ui::DetailKind::alliance);
    settings.language="en";
    round.touch(settings,nav,live,1200,Gesture::tap,500,243,800);
    CHECK(round.aircraft.alliance_members);
    ui::render(mini,view);save(output+"/mini-alliance-members.ppm",mini);
    round.touch(settings,nav,live,1200,Gesture::up,500,540,800);
    CHECK(round.aircraft.alliance_offset==1);
    round.touch(settings,nav,live,1200,Gesture::tap,410,317,800);
    CHECK(round.aircraft.kind==ui::DetailKind::airline&&round.aircraft.aircraft.catalog->airline_id=="LNA");
    round.touch(settings,nav,live,1200,Gesture::right,400,312,800);
    CHECK(round.aircraft.kind==ui::DetailKind::alliance&&round.aircraft.alliance_offset==1);
    round.touch(settings,nav,live,1200,Gesture::right,400,312,800);
    CHECK(round.aircraft.kind==ui::DetailKind::airline&&round.aircraft.aircraft.catalog->airline_id=="SRA");
    view.round_details=nullptr;
    unsigned tab=0;
    const auto kind=ui::plus_detail_hit(view,1075,90,tab);
    CHECK(kind==ui::DetailKind::alliance&&!ui::plus_airline_hit(view,1075,90));
    ui::render_plus(plus,view,controls,nullptr);save(output+"/plus-aircraft-alliance.ppm",plus);
    ui::PlusDetailState detail;detail.open(kind,aircraft,live,settings);
    view.detail=&detail;
    ui::render_plus(plus,view,controls,nullptr);save(output+"/plus-alliance-detail.ppm",plus);
    ui::plus_detail_touch(detail,settings,Gesture::up,800,360,&live);
    CHECK(detail.alliance_offset==1);
    ui::plus_detail_touch(detail,settings,Gesture::tap,820,165,&live);
    CHECK(detail.kind==ui::DetailKind::airline&&detail.aircraft.catalog->airline_id=="LNA");
    ui::plus_detail_touch(detail,settings,Gesture::tap,100,37,&live);
    CHECK(detail.kind==ui::DetailKind::alliance&&detail.alliance_offset==1);
    CHECK(detail.back());
    detail.open(ui::DetailKind::airline,aircraft,live,settings);
    ui::render_plus(plus,view,controls,nullptr);save(output+"/plus-airline-alliance.ppm",plus);
    ui::plus_detail_touch(detail,settings,Gesture::tap,590,143,&live);
    CHECK(detail.kind==ui::DetailKind::alliance);
    ui::plus_detail_touch(detail,settings,Gesture::tap,110,647,&live);
    CHECK(detail.alliance_url==alliance->wikipedia_de);
    CHECK(!detail.back()&&!detail.back()&&detail.kind==ui::DetailKind::airline);
    auto without_logo=std::make_shared<AirlineAlliance>(*alliance);without_logo->logo.reset();live.alliance=without_logo;
    ui::plus_detail_touch(detail,settings,Gesture::tap,590,143,&live);
    CHECK(detail.kind==ui::DetailKind::alliance&&detail.alliance&&!detail.alliance->logo);
}
void typed_alliance_cases(const std::string& output){
    DirectoryFiles package(output+"/fixture-alliances");
    CatalogResolver resolver(package);resolver.refresh(true);
    CatalogLibrary catalog(package);
    auto resolve=[&](const char* registration,const char* variant,const char* icao){
        Aircraft aircraft;aircraft.registration=registration;aircraft.type_icao=variant;
        aircraft.icao24=icao;aircraft.callsign="AFR107";aircraft.airline_icao="AFR";
        resolver.enrich(aircraft);CHECK(aircraft.catalog);return aircraft;
    };
    const auto passenger=resolve("F-GSPA","A359","abc001");
    const auto freighter=resolve("F-GSPF","A320","abc002");
    CHECK(passenger.catalog->role==ServiceRole::passenger&&freighter.catalog->role==ServiceRole::cargo);
    CHECK(resolve("F-GSPF","A359","abc002").catalog->role==ServiceRole::cargo);
    const auto undecided=resolve("F-GSPU","A320","abc003");
    CHECK(undecided.catalog->role==ServiceRole::unknown);
    CHECK(!catalog.alliance_for(undecided.catalog->airline_id,undecided.catalog->role));
    const auto wet_lease=resolve("PH-ABC","A320","abc004");
    CHECK(wet_lease.catalog->role==ServiceRole::cargo&&wet_lease.catalog->airline_id=="KLM");
    CHECK(!catalog.alliance_for(wet_lease.catalog->airline_id,wet_lease.catalog->role));
    Settings settings;settings.display_theme="light";
    Navigation nav;
    ui::PlusControls controls;
    std::vector<std::uint16_t> pixels(1280*720);
    ui::Canvas mini(pixels.data(),800),plus(pixels.data(),1280,720);
    for(const auto* aircraft:{&passenger,&freighter}){
        const auto& id=*aircraft->catalog;
        CHECK(id.airline_id=="AFR");
        const bool cargo=id.role==ServiceRole::cargo;
        const std::string suffix=cargo?"cargo":"passenger";
        auto alliance=catalog.alliance_for(id.airline_id,id.role);
        CHECK(alliance&&alliance->id==(cargo?"skyteam-cargo":"skyteam"));
        LiveSnapshot live;live.alliance=alliance;live.alliance_airline=id.airline_id;live.alliance_role=id.role;
        live.selected_aircraft=PositionedAircraft{*aircraft,4.2,3};live.selected_icao24=aircraft->icao24;
        CHECK(!ui::displayed_alliance(live,cargo?passenger:freighter));
        ui::View view{settings,nav,live,1000,false,{}};
        ui::RoundDetails round;
        round.aircraft.open(ui::DetailKind::airline,*aircraft,live,settings);
        view.round_details=&round;ui::render(mini,view);save(output+"/mini-"+suffix+"-badge.ppm",mini);
        round.touch(settings,nav,live,1200,Gesture::tap,400,320,800);
        CHECK(round.aircraft.kind==ui::DetailKind::alliance&&round.aircraft.alliance->id==alliance->id);
        ui::render(mini,view);save(output+"/mini-"+suffix+"-detail.ppm",mini);
        view.round_details=nullptr;
        ui::render_plus(plus,view,controls,nullptr);save(output+"/plus-"+suffix+"-badge.ppm",plus);
        unsigned tab=0;
        auto detail_kind=ui::plus_detail_hit(view,1075,90,tab);CHECK(detail_kind==ui::DetailKind::alliance);
        ui::PlusDetailState detail;detail.open(detail_kind,*aircraft,live,settings);view.detail=&detail;
        CHECK(detail.alliance&&detail.alliance->id==alliance->id);
        ui::render_plus(plus,view,controls,nullptr);save(output+"/plus-"+suffix+"-detail.ppm",plus);
    }
}
int main(int argc,char** argv){CHECK(argc==2);aircraft_source_label_cases();aircraft_detail_ui_cases(argv[1]);round_detail_cases(argv[1]);alliance_cases(argv[1]);typed_alliance_cases(argv[1]);std::cout<<checks<<" aircraft detail UI checks passed\n";}
