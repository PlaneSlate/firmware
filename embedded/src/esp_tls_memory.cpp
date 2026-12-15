#include "esp_services.hpp"
#include <esp_heap_caps.h>
#include <mbedtls/platform.h>
#include <limits>

namespace planeslate::esp {
namespace {
void* tls_calloc(std::size_t count,std::size_t size){
    if(size&&count>std::numeric_limits<std::size_t>::max()/size)return nullptr;
    // Match ESP-IDF's supported external TLS allocator. Preserve internal RAM
    // for Wi-Fi, DMA and task stacks; never silently fall back to that pool.
    return heap_caps_calloc(count,size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
}
}
bool configure_tls_memory(){
    // Register once during setup, before Wi-Fi and any TLS task can start.
    if(!heap_caps_get_total_size(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT))return false;
    return mbedtls_platform_set_calloc_free(tls_calloc,heap_caps_free)==0;
}
}
