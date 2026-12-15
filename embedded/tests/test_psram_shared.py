"""Exercise the firmware-only optional shared allocation path with heap faults."""
import argparse
from pathlib import Path
import subprocess
import tempfile

def main():
    p=argparse.ArgumentParser();p.add_argument('--compiler',required=True);a=p.parse_args()
    include=Path(__file__).resolve().parents[1]/'lib/services/include'
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        (root/'esp_heap_caps.h').write_text('''#pragma once
#include <cstdlib>
inline constexpr unsigned MALLOC_CAP_INTERNAL=1,MALLOC_CAP_8BIT=2,MALLOC_CAP_SPIRAM=4;
inline unsigned fail_caps=0,allocations=0,frees=0;
inline void* heap_caps_malloc(size_t n,unsigned caps){if(caps&fail_caps)return nullptr; ++allocations;return std::malloc(n);}
inline void heap_caps_free(void* p){if(p){++frees;std::free(p);}}
''')
        (root/'case.cpp').write_text('''#include "planeslate/psram_allocator.hpp"
#include <cassert>
struct Payload {static inline int alive=0; int value;Payload(int v):value(v){++alive;}~Payload(){--alive;}};
int main(){
 fail_caps=MALLOC_CAP_SPIRAM;
 assert(!planeslate::detail::try_make_psram_shared<Payload>(7));
 assert(allocations==0&&frees==0&&Payload::alive==0);
 fail_caps=MALLOC_CAP_INTERNAL;
 assert(!planeslate::detail::try_make_psram_shared<Payload>(7));
 assert(allocations==1&&frees==1&&Payload::alive==0);
 fail_caps=0;
 {auto p=planeslate::detail::try_make_psram_shared<Payload>(42);assert(p&&p->value==42);
  {auto copy=p;p.reset();assert(copy->value==42&&Payload::alive==1);}
  assert(Payload::alive==0);}
 assert(allocations==frees);
}
''')
        exe=root/'case.exe'
        subprocess.run([a.compiler,'c++','-std=c++17','-DARDUINO_ARCH_ESP32',f'-I{root}',f'-I{include}',str(root/'case.cpp'),'-o',str(exe)],check=True)
        subprocess.run([str(exe)],check=True)
    print('PASS: external OOM, internal-control OOM, shared lifetime and balanced frees')

if __name__=='__main__':main()
