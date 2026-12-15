#pragma once
#include <cassert>
#include <cstdint>
#include <memory>
#include <string>
inline unsigned fake_ms=0;
inline unsigned millis(){return fake_ms;}
inline void delay(unsigned ms){fake_ms+=ms;}
struct IPAddress {};
inline bool dns_ok=true,connect_ok=true;
inline int handshake_result=0,handshakes=0;
inline std::string server_name;
struct FakeNetwork {bool hostByName(const char*,IPAddress&){fake_ms+=4;return dns_ok;}};
inline FakeNetwork Network;
struct sslclient_context {int last_error=0;};
inline int ssl_starttls_handshake(sslclient_context*){++handshakes;fake_ms+=7;return handshake_result;}
class NetworkClientSecure {
protected:
    std::shared_ptr<sslclient_context> sslclient=std::make_shared<sslclient_context>();
    bool _stillinPlainStart=false;
    bool bundle=false;
    const char *_CA_cert=nullptr,*_cert=nullptr,*_private_key=nullptr;
    int _timeout=0;
public:
    virtual ~NetworkClientSecure()=default;
    bool stopped=false;
    virtual int connect(const char*,std::uint16_t){return -99;}
    virtual int connect(const char*,std::uint16_t,std::int32_t){return -99;}
    int connect(IPAddress,std::uint16_t,const char* host,const char*,const char*,const char*){
        assert(bundle&&_stillinPlainStart&&_timeout>0);server_name=host;fake_ms+=5;
        if(!connect_ok)sslclient->last_error=-1;
        return connect_ok;
    }
    void useBuiltinCACertBundle(){bundle=true;}
    void setPlainStart(){_stillinPlainStart=true;}
    bool stillInPlainStart()const{return _stillinPlainStart;}
    void stop(){stopped=true;}
    virtual std::uint8_t connected(){return stopped?0:1;}
    virtual int available(){return 0;}
    virtual int read(){return -1;}
    virtual int read(std::uint8_t*,std::size_t){return -1;}
    virtual std::size_t readBytes(char*,std::size_t){return 0;}
    virtual std::size_t readBytes(std::uint8_t*,std::size_t){return 0;}
};
