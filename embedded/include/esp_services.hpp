#pragma once
#include "planeslate/services.hpp"
#include "planeslate/network_diagnostics.hpp"
#include <nvs.h>
#include <functional>

namespace planeslate::esp {
bool configure_tls_memory();
struct TrafficNetworkDiagnostics {
    bool fi=false;
    unsigned attempts=0, failures=0, consecutive_failures=0;
    int http=0,tls=0;
    std::uint32_t attempted_at=0,duration_ms=0,internal_free=0,internal_largest=0;
    ProviderHistory history;
};
TrafficNetworkDiagnostics traffic_network_diagnostics();
HttpReply post_missing_report(const std::string&, const std::function<bool()>& current, MissingReportKind kind = MissingReportKind::livery);
class HttpsTransport final : public HttpTransport {
public:
    HttpReply get(const std::string& url, std::size_t limit) override;
    HttpReply get_receiver(const std::string&,std::size_t) override;
};
// Settings stay in local flash even when the SD card is removed.
class SettingsFiles final : public Files {
public:
    bool begin();
    Blob read(const std::string&, std::size_t limit) override;
    std::unique_ptr<Reader> open(const std::string&) override { return {}; }
    bool write_sync(const std::string&, const std::string&) override;
    bool remove(const std::string&) override;
    bool list(std::vector<std::string>&) override;
private:
    nvs_handle_t handle_ = 0;
    bool ready_ = false;
};
} // namespace planeslate::esp
