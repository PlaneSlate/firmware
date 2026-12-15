#pragma once
#include <cstdint>
namespace planeslate {
struct RouteTiming {
    std::uint32_t id=0,selection_ms=0,admission_ms=0,queue_ms=0,dns_ms=0,connect_ms=0,tls_ms=0,headers_ms=0,body_ms=0,network_ms=0,pickup_ms=0,parse_us=0;
    int http=0;bool probe=false,observed=false;
};
}
