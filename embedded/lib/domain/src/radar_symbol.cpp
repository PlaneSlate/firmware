#include "planeslate/radar_symbol.hpp"
#include <algorithm>
#include "planeslate/reference_mappings.hpp"
namespace planeslate {
int radar_category(const Aircraft& a){
    if(a.ogn_only()){
        switch(a.ogn_category){
            case 1:case 6:case 7:return 5;
            case 3:return 4;
            case 2:case 4:case 5:case 8:case 13:return 2;
            case 9:
                if(const auto* known=type_mapping(reference::mappings,a.type_icao)){
                    const int assigned=radar_category_index(known->radar_symbol);if(assigned>=0)return assigned;
                }
                return 1;
            case 11:case 12:return 6;
            default:break;
        }
    }
    if(a.catalog){
        const auto& c=*a.catalog;const int explicit_category=radar_category_index(c.radar_symbol);
        if(explicit_category>=0)return explicit_category;
        if(!c.radar_assignment_present)if(const auto* known=type_mapping(reference::mappings,a.type_icao)){const int assigned=radar_category_index(known->radar_symbol);if(assigned>=0)return assigned;}
        std::string type=c.aircraft_type;
        std::transform(type.begin(),type.end(),type.begin(),[](unsigned char x){return x>='A'&&x<='Z'?x+32:x;});
        if(type=="helicopter"||type=="rotorcraft")return 4;
        if(type=="glider")return 5;
        if(type=="balloon"||type=="airship")return 6;
        if(type=="business jet"||type=="businessjet")return 3;
        if(type=="fighter"||type=="military jet")return 7;
        if(type=="landplane"&&(c.wake_turbulence_category=="H"||c.wake_turbulence_category=="J"))return 1;
        if(type=="landplane"&&c.wake_turbulence_category=="L"&&c.engine_type=="Piston")return 2;
    }
    if(!a.catalog)if(const auto* known=type_mapping(reference::mappings,a.type_icao)){const int assigned=radar_category_index(known->radar_symbol);if(assigned>=0)return assigned;}
    // Only unambiguous emitter categories, not A2/A3 or high-performance A6.
    if(a.emitter_category=="A1")return 2;
    if(a.emitter_category=="A4"||a.emitter_category=="A5")return 1;
    if(a.emitter_category=="A7")return 4;
    if(a.emitter_category=="B1")return 5;
    if(a.emitter_category=="B2")return 6;
    return -1;
}
}
