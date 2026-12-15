#pragma once
#include <memory>
#include <cstdlib>
#include <limits>
#include <utility>
#if defined(ARDUINO_ARCH_ESP32)
#include <esp_heap_caps.h>
#endif
namespace planeslate::detail {
template<class T> struct InternalAllocator {
    using value_type=T;
    InternalAllocator()=default;template<class U>InternalAllocator(const InternalAllocator<U>&){}
    T* allocate(std::size_t n){
#if defined(ARDUINO_ARCH_ESP32)
        if(n>std::numeric_limits<std::size_t>::max()/sizeof(T))std::abort();
        auto* p=heap_caps_malloc(n*sizeof(T),MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);if(!p)std::abort();return static_cast<T*>(p);
#else
        return std::allocator<T>{}.allocate(n);
#endif
    }
    void deallocate(T* p,std::size_t n){
#if defined(ARDUINO_ARCH_ESP32)
        (void)n;heap_caps_free(p);
#else
        std::allocator<T>{}.deallocate(p,n);
#endif
    }
    template<class U>bool operator==(const InternalAllocator<U>&)const{return true;}
    template<class U>bool operator!=(const InternalAllocator<U>&)const{return false;}
};

// Keep the reference-count control block in normal task memory; only the
// immutable payload belongs in external RAM and is shared across UI snapshots.
template<class T,class... Args> std::shared_ptr<T> make_psram_shared(Args&&... args){
#if defined(ARDUINO_ARCH_ESP32)
    auto* raw=heap_caps_malloc(sizeof(T),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!raw)std::abort();
    auto* value=new(raw)T(std::forward<Args>(args)...);
    return std::shared_ptr<T>(value,[](T* p){p->~T();heap_caps_free(p);},InternalAllocator<T>{});
#else
    return std::make_shared<T>(std::forward<Args>(args)...);
#endif
}
// Reserve both allocations before constructing an optional catalog payload.
// std::shared_ptr's ordinary internal allocator aborts on OOM in no-exception
// firmware; checking only its external payload allocation is insufficient.
template<class T> struct ReservedControlAllocator {
    using value_type=T;
    void* memory;
    explicit ReservedControlAllocator(void* p):memory(p){}
    template<class U>ReservedControlAllocator(const ReservedControlAllocator<U>& a):memory(a.memory){}
    T* allocate(std::size_t n){
        static_assert(sizeof(T)<=128,"Increase the reserved shared control block");
        if(n!=1)std::abort();
        return static_cast<T*>(memory);
    }
    void deallocate(T* p,std::size_t){
#if defined(ARDUINO_ARCH_ESP32)
        heap_caps_free(p);
#else
        std::free(p);
#endif
    }
    template<class U>bool operator==(const ReservedControlAllocator<U>& a)const{return memory==a.memory;}
    template<class U>bool operator!=(const ReservedControlAllocator<U>& a)const{return !(*this==a);}
};
template<class T,class... Args> std::shared_ptr<T> try_make_psram_shared(Args&&... args){
#if defined(ARDUINO_ARCH_ESP32)
    auto* raw=heap_caps_malloc(sizeof(T),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!raw)return {};
    auto* control=heap_caps_malloc(128,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT);
    if(!control){heap_caps_free(raw);return {};}
    auto* value=new(raw)T(std::forward<Args>(args)...);
    return std::shared_ptr<T>(value,[](T* p){p->~T();heap_caps_free(p);},ReservedControlAllocator<T>{control});
#else
    return std::make_shared<T>(std::forward<Args>(args)...);
#endif
}
template<class T> struct PsramAllocator {
    using value_type=T;
    PsramAllocator()=default;template<class U>PsramAllocator(const PsramAllocator<U>&){}
    T* allocate(std::size_t n){
#if defined(ARDUINO_ARCH_ESP32)
        if(n>std::numeric_limits<std::size_t>::max()/sizeof(T))std::abort();
        auto* p=heap_caps_malloc(n*sizeof(T),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);if(!p)std::abort();return static_cast<T*>(p);
#else
        return std::allocator<T>{}.allocate(n);
#endif
    }
    void deallocate(T* p,std::size_t n){
#if defined(ARDUINO_ARCH_ESP32)
        (void)n;std::free(p);
#else
        std::allocator<T>{}.deallocate(p,n);
#endif
    }
    template<class U>bool operator==(const PsramAllocator<U>&)const{return true;}
    template<class U>bool operator!=(const PsramAllocator<U>&)const{return false;}
};
}
