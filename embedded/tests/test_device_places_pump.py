"""Run the ESP device-search/HTTP-accept slice with a disconnected browser."""
import argparse
from pathlib import Path
import subprocess
import tempfile

def main():
    p=argparse.ArgumentParser();p.add_argument('--compiler',required=True);a=p.parse_args()
    source=(Path(__file__).resolve().parents[1]/'src/esp_setup.cpp').read_text(encoding='utf-8')
    tick=source[source.index('void tick_setup(Millis now) {'):]
    begin=tick.index('if (api->restart_due(now) && !serving)')
    begin=tick.index('\n',begin)+1
    pump=tick[begin:tick.index('    Millis idle_limit=',begin)]
    harness=r'''
#include <cassert>
#include <optional>
#include <string>
struct SetupResponse {int status;std::string body;};
struct Search {
 int steps=0,cancels=0;bool error=false;
 bool step(){return ++steps>=3;}bool failed(){return error;}
 std::string result(){return "[result]";}void cancel(){++cancels;}
} device_place_search;
bool device_place_pending=true,place_pending=false,installing=false;
std::optional<SetupResponse> device_place_result;
struct Client {bool connected(){return false;} explicit operator bool(){return false;}void setNoDelay(bool){}} client;
struct Server {Client accept(){return {};}} server;
unsigned started=0,last_io=0;
void disconnect(){}
void tick(unsigned now){
''' + pump + r'''
}
void reset(){device_place_search={};device_place_result.reset();device_place_pending=true;place_pending=false;installing=false;}
int main(){
 for(int i=0;i<3;++i)tick(i);
 assert(!device_place_pending&&device_place_result&&device_place_result->status==200);
 assert(device_place_result->body=="[result]"&&device_place_search.cancels==1);
 reset();place_pending=true;tick(1);assert(device_place_search.steps==0);
 place_pending=false;for(int i=0;i<3;++i)tick(i);assert(device_place_result->status==200);
 reset();device_place_search.error=true;for(int i=0;i<3;++i)tick(i);assert(device_place_result->status==503);
 reset();installing=true;tick(1);assert(!device_place_pending&&device_place_result->status==503&&device_place_search.cancels==1);
}
'''
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp);cpp=root/'pump.cpp';cpp.write_text(harness)
        for model in ('MINI','PLUS'):
            exe=root/(model+'.exe')
            subprocess.run([a.compiler,'c++','-std=c++17',f'-DPLANESLATE_{model}',str(cpp),'-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)
    print('PASS: Mini/Plus search without browser, WebUI search arbitration, search errors and installation cancellation')

if __name__=='__main__':main()
