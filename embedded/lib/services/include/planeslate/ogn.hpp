#pragma once
#include "planeslate/services.hpp"
#include <string_view>

namespace planeslate {


constexpr Millis ogn_fresh=60000,ogn_expiry=180000,ogn_directory_lifetime=86400000;
enum class OgnConnection { disabled,disconnected,connecting,connected,error };
struct OgnStatus {
    OgnConnection connection=OgnConnection::disabled;
    std::optional<Millis> last_position,directory_updated;
    unsigned active=0,reconnects=0,parser_errors=0;
    bool directory_ready=false;
    const char* error="";
    OgnConnection receiver=OgnConnection::disabled;
    const char* receiver_error="";
    const char* directory_error="";
};
const char* ogn_connection_name(OgnConnection);
std::string ogn_login(Position,unsigned);
bool ogn_login_accepted(std::string_view);
Millis ogn_retry_delay(unsigned attempts,unsigned random);

class OgnLines {
public:
    enum class Result { pending,line,overflow };
    Result push(char);
    std::string_view line()const{return {buffer_.data(),length_};}
    void clear(){length_=0;overflow_=false;finished_=false;}
private:
    std::array<char,512> buffer_{};
    std::size_t length_=0;
    bool overflow_=false,finished_=false;
};
struct OgnPacket {
    std::uint32_t key=0;
    unsigned category=0;
    bool withheld=false;
    std::int64_t utc=0;
    Position position{};
    std::optional<double> altitude_ft,speed_kt,track,climb_fpm;
    std::string_view receiver; // Only valid while the APRS line buffer is valid.
    std::string_view protocol; // Only valid while the APRS line buffer is valid.
    unsigned sources=traffic_ogn;
    bool flarm_beacon=false;
};
enum class OgnParse { ignored,invalid,position };
OgnParse parse_ogn(std::string_view,std::int64_t utc,OgnPacket&);

class OgnDirectory {
public:
    bool line(std::string_view);
    bool allocate();
    bool finish();
    struct Entry {
        static constexpr std::uint32_t tracking_disabled=0xffffffff;
        std::uint32_t key,offset;
        bool trackable()const{return offset!=tracking_disabled;}
        bool identifiable()const{return trackable()&&offset!=0;}
    };
    const Entry* find(std::uint32_t)const;
    void identify(const Entry&,Aircraft&)const;
private:
    struct Free { void operator()(void* p)const{std::free(p);} };
    std::unique_ptr<Entry[],Free> entries_;
    std::unique_ptr<char[],Free> text_;
    std::size_t count_=0,text_size_=0;
#if defined(PLANESLATE_MICRO_480)
    std::size_t text_capacity_=0;
    bool reserve_text(std::size_t required);
#endif
    bool header_=false;
    unsigned rows_=0;
};

class OgnTracks {
public:
    static constexpr unsigned capacity=64;
    void clear(){slots_={};}
    void ingest(const OgnPacket&,const OgnDirectory&,Position,const OgnSettings&,Millis,std::int64_t);
    std::vector<Aircraft> snapshot(const OgnDirectory&,Millis);
private:
    struct Slot {
        OgnPacket packet;
        Millis at=0;
        unsigned serial=0;
        std::array<char,17> receiver{};
        std::array<char,7> protocol{};
    };
    std::array<Slot,capacity> slots_{};
    unsigned serial_=0;
};

std::uint32_t ogn_directory_key(std::string_view);
void merge_ogn(std::vector<PositionedAircraft>&,const std::vector<Aircraft>&,Position,unsigned,bool,Millis,bool prefer_flarm=false);
void combine_flarm(std::vector<Aircraft>&,std::vector<Aircraft>);
}
