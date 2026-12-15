#include "esp_services.hpp"
#include "esp_heap_caps.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <limits>
std::size_t capacity=0;unsigned calls=0,registrations=0,frees=0;
void*(*allocate)(std::size_t,std::size_t)=nullptr;void(*release)(void*)=nullptr;
std::size_t heap_caps_get_total_size(unsigned caps){assert(caps==(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));return capacity;}
void* heap_caps_calloc(std::size_t n,std::size_t size,unsigned caps){assert(caps==(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));++calls;return std::calloc(n,size);}
void heap_caps_free(void* p){++frees;std::free(p);}
int mbedtls_platform_set_calloc_free(void*(*a)(std::size_t,std::size_t),void(*f)(void*)){++registrations;allocate=a;release=f;return 0;}
int main(){
    assert(!planeslate::esp::configure_tls_memory()&&registrations==0);
    capacity=8*1024*1024;assert(planeslate::esp::configure_tls_memory()&&registrations==1);
    auto* bytes=static_cast<unsigned char*>(allocate(2,16384));assert(bytes&&calls==1);
    for(unsigned i=0;i<32768;++i)assert(bytes[i]==0);
    release(bytes);assert(frees==1);
    assert(!allocate(std::numeric_limits<std::size_t>::max(),2)&&calls==1);
    std::cout<<"TLS allocator: missing PSRAM rejected, external-only zeroed allocations, free and overflow passed\n";
}
