#include "esp_diagnostic_client.hpp"
#include <cassert>
using namespace planeslate;
using namespace planeslate::esp;
int main(){
    DiagnosticSecureClient client;client.useBuiltinCACertBundle();
    dns_ok=false;assert(!client.connect("example.test",443,10000));
    assert(client.trace.phase==ConnectionPhase::dns&&handshakes==0);
    dns_ok=true;connect_ok=false;assert(!client.connect("example.test",443,10000));
    assert(client.trace.phase==ConnectionPhase::connect&&handshakes==0&&client.trace.tls==-1);
    connect_ok=true;handshake_result=-9984;assert(!client.connect("example.test",443,10000));
    assert(client.trace.phase==ConnectionPhase::tls&&client.trace.tls==-9984&&client.stopped);
    handshake_result=0;assert(client.connect("example.test",443,10000));
    assert(!client.stillInPlainStart()&&client.trace.phase==ConnectionPhase::response);
    assert(server_name=="example.test"&&client.trace.dns_ms==4&&client.trace.connect_ms==5&&client.trace.tls_ms==7);
    client.deadline(25);client.stopped=false;
    char body[4];assert(client.readBytes(body,sizeof(body))==0);
    assert(client.deadline_hit&&!client.connected()&&client.available()==0&&client.stopped);
    fake_ms=0xfffffff0u;client.deadline(30);client.stopped=false;
    fake_ms=10;assert(!client.expired());fake_ms=15;assert(client.expired());
    assert(client.trace.tls==0); // Failed attempt must not pollute the next one.
}
