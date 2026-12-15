// Disk protocol follows ESP-IDF diskio_sdmmc.c (Espressif, Apache-2.0).
// The additional cache is read-only; all writes still reach sdmmc_write_sectors.
#if defined(PLANESLATE_PLUS) || defined(PLANESLATE_MINI) || defined(PLANESLATE_MICRO)
#include "esp_sd_read_cache.hpp"
#include "sd_sector_cache.hpp"
#include <Arduino.h>
#include <diskio_impl.h>
#include <diskio_sdmmc.h>
#include <esp_heap_caps.h>
#include <memory>
#include <new>
namespace planeslate::esp {
namespace {
#if defined(PLANESLATE_MICRO)
using Cache=SdSectorCache<64,16>; // 512 KiB; leave room for the Micro's display and TLS.
#else
using Cache=SdSectorCache<>; // 2 MiB on the P4 products.
#endif
sdmmc_card_t* media=nullptr;
BYTE drive=FF_DRV_NOT_USED;
Cache::Entry* entries=nullptr;
std::uint8_t* bytes=nullptr;
std::unique_ptr<Cache> cache;
bool valid(BYTE p){return media&&p==drive;}
DSTATUS status(BYTE p){
    if(!valid(p))return STA_NOINIT;
    if(sdmmc_get_status(media)!=ESP_OK){if(cache)cache->clear();return STA_NOINIT;}
    return 0;
}
DRESULT read(BYTE p,BYTE* target,DWORD sector,UINT count){
    if(!valid(p))return RES_NOTRDY;
    if(!target||!count||std::uint64_t(sector)+count>media->csd.capacity)return RES_PARERR;
    const auto physical=[](std::uint8_t* data,std::uint32_t start,unsigned n){
        const auto result=sdmmc_read_sectors(media,data,start,n);
        if(result!=ESP_OK)Serial.printf("[sd-cache] read failed: %s (%u sectors)\n",esp_err_to_name(result),n);
        return result==ESP_OK;
    };
    return (cache?cache->read(target,sector,count,physical):physical(target,sector,count))?RES_OK:RES_ERROR;
}
DRESULT write(BYTE p,const BYTE* data,DWORD sector,UINT count){
    if(!valid(p))return RES_NOTRDY;
    if(!data||!count||std::uint64_t(sector)+count>media->csd.capacity)return RES_PARERR;
    if(cache)cache->invalidate(sector,count);
    const auto result=sdmmc_write_sectors(media,data,sector,count);
    if(result!=ESP_OK){
        Serial.printf("[sd-cache] write failed: %s (%u sectors)\n",esp_err_to_name(result),count);
        if(cache)cache->clear();return RES_ERROR;
    }
    return RES_OK;
}
DRESULT ioctl(BYTE p,BYTE command,void* data){
    if(!valid(p))return RES_NOTRDY;
    if(command==CTRL_SYNC)return RES_OK; // Same synchronous-write contract as IDF's SDMMC adapter.
    if(!data)return RES_PARERR;
    switch(command){
    case GET_SECTOR_COUNT:*static_cast<DWORD*>(data)=media->csd.capacity;return RES_OK;
    case GET_SECTOR_SIZE:*static_cast<WORD*>(data)=media->csd.sector_size;return RES_OK;
    case GET_BLOCK_SIZE:return RES_ERROR;
#if FF_USE_TRIM
    case CTRL_TRIM:{
        const auto range=static_cast<DWORD*>(data);
        if(range[1]<range[0]||range[1]>=media->csd.capacity)return RES_PARERR;
        if(cache)cache->clear();
        if(sdmmc_can_trim(media)!=ESP_OK)return RES_PARERR;
        const auto mode=sdmmc_can_discard(media)==ESP_OK?SDMMC_DISCARD_ARG:SDMMC_ERASE_ARG;
        return sdmmc_erase_sectors(media,range[0],range[1]-range[0]+1,mode)==ESP_OK?RES_OK:RES_ERROR;
    }
#endif
    default:return RES_ERROR;
    }
}
}
void log_sd_read_cache(){if(cache)Serial.printf("[sd-cache] hits=%lu physical_reads=%lu bytes=%u\n",static_cast<unsigned long>(cache->hits),static_cast<unsigned long>(cache->physical_reads),Cache::slots*Cache::sector_bytes);}
void stop_sd_read_cache(){
    if(media&&drive!=FF_DRV_NOT_USED){
        // Restore the SDK adapter before VFS unmounts/frees its registered card.
        ff_diskio_register_sdmmc(drive,media);ff_sdmmc_set_disk_status_check(drive,true);
    }
    log_sd_read_cache();cache.reset();heap_caps_free(entries);heap_caps_free(bytes);
    entries=nullptr;bytes=nullptr;media=nullptr;drive=FF_DRV_NOT_USED;
}
void start_sd_read_cache(sdmmc_card_t* card){
    if(!card||card->csd.sector_size!=Cache::sector_bytes)return;
    const auto p=ff_diskio_get_pdrv_card(card);if(p==FF_DRV_NOT_USED)return;
    entries=static_cast<Cache::Entry*>(heap_caps_calloc(Cache::slots,sizeof(Cache::Entry),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    bytes=static_cast<std::uint8_t*>(heap_caps_malloc(Cache::slots*Cache::sector_bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT));
    if(!entries||!bytes){heap_caps_free(entries);heap_caps_free(bytes);entries=nullptr;bytes=nullptr;Serial.println("[sd-cache] unavailable; using physical reads");return;}
    for(unsigned i=0;i<Cache::slots;++i)new(entries+i) Cache::Entry{};
    cache.reset(new(std::nothrow) Cache(entries,bytes));
    if(!cache){heap_caps_free(entries);heap_caps_free(bytes);entries=nullptr;bytes=nullptr;return;}
    media=card;drive=p;
    static const ff_diskio_impl_t driver={status,status,read,write,ioctl};
    ff_diskio_register(drive,&driver);
    Serial.printf("[sd-cache] enabled bytes=%u slots=%u\n",Cache::slots*Cache::sector_bytes,Cache::slots);
}
}
#endif
