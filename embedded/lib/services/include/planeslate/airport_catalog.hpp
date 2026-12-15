#pragma once
#include "planeslate/services.hpp"
#include <functional>
namespace planeslate {
struct Image;
enum class AirportType : unsigned char {large,medium,small,heliport,seaplane,balloon,closed};
inline bool airport_enabled(const Settings& settings,AirportType type){
    const auto index=static_cast<unsigned>(type);
    return settings.show_airports&&index<settings.airport_categories.size()&&settings.airport_categories[index];
}
struct AirportFacility {
    std::string first,second,surface;
    std::optional<double> length_m,width_m;
    bool closed=false,lighted=false;
    bool helipad() const {return first.find('H')!=std::string::npos||second.find('H')!=std::string::npos;}
};
struct Airport {
    std::string id,ident,name,city,country,icao,iata,description,description_de,description_en,website,wikipedia_url;
    Position position;
    AirportType type=AirportType::small;
    std::optional<double> elevation_m;
    std::optional<std::uint64_t> passengers;
    std::optional<unsigned> gates;
    std::optional<bool> scheduled_service;
    unsigned passengers_year=0;
    struct Logo {std::string path,hash;unsigned offset=0,bytes=0,width=0,height=0;} logo;
    std::string maps_json,payload_path;
    unsigned payload_start=0,payload_end=0;
    std::vector<AirportFacility> facilities;
};
std::shared_ptr<const Image> airport_logo(Files&,const Airport&,Layout,const std::function<bool()>& current={},unsigned max_width=0,unsigned max_height=0);
using AirportList=std::vector<Airport>;
// Only the SD/data task reads the catalog; the UI receives immutable bounded snapshots.
class AirportCatalog {
public:
    explicit AirportCatalog(Files& files):files_(files){}
    std::shared_ptr<const AirportList> nearby(Position,double radius_km,const std::function<bool()>& current,const std::array<bool,7>& categories={{true,true,true,true,true,true,true}});
    const std::string& error()const{return error_;}
    void invalidate(){manifest_.clear();cached_.reset();}
private:
    Files& files_;
    std::string manifest_,error_;
    Position center_{};
    double radius_=0;
    std::array<bool,7> categories_{};
    std::shared_ptr<const AirportList> cached_;
};
}
