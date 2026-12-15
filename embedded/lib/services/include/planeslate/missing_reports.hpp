#pragma once
#include "planeslate/services.hpp"
#include <functional>
namespace planeslate {
// Called on the SD owner task. Reports include type/operator pairs and optional aircraft registration.
class MissingReports {
public:
    struct AirlineStatus { unsigned entries=0,evictions=0;std::string state="Not checked"; };
    const AirlineStatus& airline_status()const{return airline_status_;}
    using Send = std::function<bool(const std::string&)>;
    explicit MissingReports(Files& files) : store_(files) {}
    bool submit(const std::string& type, const std::string& airline, const LiveryResult&,
                const std::string& product, bool enabled, std::int64_t utc,
                const Send&, const std::function<bool()>& still_enabled,
                const std::string& registration = {});
    bool submit_airline(const Aircraft&, const std::string& product, bool enabled,
                        std::int64_t utc, const Send&, const std::function<bool()>& still_enabled);
    bool submit_aircraft(const Aircraft&, bool type_known, const std::string& product, bool enabled,
                         std::int64_t utc, const Send&, const std::function<bool()>& still_enabled);
private:
    AirlineStatus airline_status_;
    AtomicStore store_;
    std::int64_t next_attempt_ = 0;
    std::int64_t next_airline_attempt_ = 0;
    std::int64_t next_aircraft_attempt_ = 0;
};
}
