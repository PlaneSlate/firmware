#include "planeslate/domain.hpp"
#include "planeslate/country_ranges.hpp"
namespace planeslate {
std::string registration_country_code(const Aircraft& aircraft){
 auto stated=aircraft.registration_country;
 for(char& c:stated)if(c>='a'&&c<='z')c-=32;
 if(stated.size()==2&&stated.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ")==std::string::npos)return stated;
 for(const auto& range:country_ranges)if(aircraft.registration_country==range.name)return range.code;
 if(!valid_icao24(aircraft.icao24))return {};
 std::uint32_t address=0;for(char c:aircraft.icao24){if(c>='A'&&c<='F')c+=32;address=(address<<4)|unsigned(c<='9'?c-'0':c-'a'+10);}
 for(const auto& range:country_ranges)if(address>=range.start&&address<=range.end)return range.code;
 return {};
}
}
