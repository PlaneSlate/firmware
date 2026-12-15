#pragma once
#include "esp_mini_diagnostics.hpp"

#include <NetworkClientSecure.h>
#include <cerrno>
#include "planeslate/network_diagnostics.hpp"

namespace planeslate::esp {
// All traffic remains TLS protected. HTTPClient receives a successful connect
// only after the verified handshake; no HTTP bytes can be sent in plain mode.
class DiagnosticSecureClient final : public NetworkClientSecure {
public:
    ProviderAttempt trace;
    // HTTPClient can retry a zero-byte body read forever on a live socket.
    // Check an absolute request budget on every stream operation, including
    // readBytes: Stream's per-byte timeout alone permits endless slow trickles.
    std::uint32_t request_started=millis(),request_budget=45000;
    bool deadline_hit=false;
    void deadline(std::uint32_t budget){request_started=millis();request_budget=budget;deadline_hit=false;}
    bool expired(){
        if(!deadline_hit&&static_cast<std::uint32_t>(millis()-request_started)>=request_budget){
            deadline_hit=true;NetworkClientSecure::stop();
        }
        return deadline_hit;
    }
    std::uint8_t connected() override {return expired()?0:NetworkClientSecure::connected();}
    int available() override {return expired()?0:NetworkClientSecure::available();}
    int read() override {return expired()?-1:NetworkClientSecure::read();}
    int read(std::uint8_t* data,std::size_t size) override {return expired()?-1:NetworkClientSecure::read(data,size);}
    std::size_t readBytes(char* data,std::size_t size) override {
        std::size_t count=0;
        while(count<size&&!expired()){
            const int value=read();
            if(value>=0)data[count++]=static_cast<char>(value);
            else if(!connected())break;
            else delay(1);
        }
        return count;
    }
    std::size_t readBytes(std::uint8_t* data,std::size_t size) override {return readBytes(reinterpret_cast<char*>(data),size);}

    using NetworkClientSecure::connect;
    int connect(const char* host,std::uint16_t port) override {return connect(host,port,10000);}
    int connect(const char* host,std::uint16_t port,std::int32_t timeout) override {
        trace={};
        mini_diag::mark(mini_diag::Lane::network,mini_diag::Phase::dns);
        trace.phase=ConnectionPhase::dns;auto started=millis();IPAddress address;
        const bool resolved=Network.hostByName(host,address);
        trace.dns_ms=millis()-started;
        if(!resolved)return 0;
        mini_diag::mark(mini_diag::Lane::network,mini_diag::Phase::connect);
        trace.phase=ConnectionPhase::connect;started=millis();_timeout=timeout;
        setPlainStart();errno=0;
        const int connected=NetworkClientSecure::connect(address,port,host,_CA_cert,_cert,_private_key);
        trace.socket_errno_snapshot=errno;trace.connect_ms=millis()-started;
        if(!connected){trace.tls=sslclient->last_error;return 0;}
        mini_diag::mark(mini_diag::Lane::network,mini_diag::Phase::tls);
        trace.phase=ConnectionPhase::tls;started=millis();
        // Equivalent to the SDK's startTLS, retaining its actual handshake code.
        const int result=ssl_starttls_handshake(sslclient.get());
        sslclient->last_error=result;trace.tls_ms=millis()-started;
        if(result<0){trace.tls=result;stop();return 0;}
        mini_diag::mark(mini_diag::Lane::network,mini_diag::Phase::response);
        _stillinPlainStart=false;trace.phase=ConnectionPhase::response;return 1;
    }
};
}
