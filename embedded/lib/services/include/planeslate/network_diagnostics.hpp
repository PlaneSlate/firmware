#pragma once
#include <array>
#include <cstdint>
namespace planeslate {
enum class ConnectionPhase { none, dns, connect, tls, response, body, complete };
inline const char* connection_phase_name(ConnectionPhase phase){
    switch(phase){case ConnectionPhase::dns:return "dns";case ConnectionPhase::connect:return "connect";
    case ConnectionPhase::tls:return "tls";case ConnectionPhase::response:return "response";
    case ConnectionPhase::body:return "body";case ConnectionPhase::complete:return "complete";default:return "none";}
}
struct ProviderAttempt {
    bool fi=false;
    std::uint32_t at_ms=0,duration_ms=0,dns_ms=0,connect_ms=0,tls_ms=0;
    std::uint32_t internal_free=0,internal_largest=0;
    int http=0,tls=0,socket_errno_snapshot=0;
    ConnectionPhase phase=ConnectionPhase::none;
};
struct ProviderHistory {std::array<ProviderAttempt,8> attempts{};unsigned count=0;};
}
