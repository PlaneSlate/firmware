#pragma once
// Local diagnostic builds only; production firmware does not include this code.
#if defined(PLANESLATE_PLACE_BENCH) && defined(PLANESLATE_MICRO)
#include "planeslate/place_search.hpp"
#include <esp_timer.h>
#include <esp_heap_caps.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstdio>
#include <cstring>
#include <array>
namespace planeslate::esp {
inline void benchmark_places(PlaceSearch::Asset airports,PlaceSearch::Asset cities){
 struct Cache {
  std::array<void*,2> data{};
  std::array<bool,2> created{};
  const char* paths[2]={"/sdcard/.planeslate-place-bench-airports.gz","/sdcard/.planeslate-place-bench-cities.gz"};
  ~Cache(){for(unsigned i=0;i<2;++i){if(data[i])heap_caps_free(data[i]);if(created[i])::unlink(paths[i]);}}
 } cache;
 const std::array<PlaceSearch::Asset,2> source{{airports,cities}};
 const auto total=airports.second+cities.second;
 if(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)<total+1536*1024){Serial.println("[places-bench] failed=psram_reserve");return;}
 Serial.printf("[places-bench] start bytes=%u psram_free=%u\n",static_cast<unsigned>(total),heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
 for(unsigned i=0;i<2;++i){
  int file=::open(cache.paths[i],O_WRONLY|O_CREAT|O_EXCL,0600);
  if(file<0){Serial.println("[places-bench] failed=scratch_create");return;}cache.created[i]=true;
  bool ok=true;for(std::size_t at=0;at<source[i].second;){auto amount=std::min<std::size_t>(16384,source[i].second-at);auto written=::write(file,source[i].first+at,amount);if(written<=0){ok=false;break;}at+=written;delay(1);}
  if(::fsync(file)!=0)ok=false;::close(file);if(!ok){Serial.println("[places-bench] failed=scratch_write");return;}
  cache.data[i]=heap_caps_malloc(source[i].second,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!cache.data[i]){Serial.println("[places-bench] failed=cache_allocate");return;}
  file=::open(cache.paths[i],O_RDONLY);if(file<0){Serial.println("[places-bench] failed=scratch_read_open");return;}
  const auto started=esp_timer_get_time();
  for(std::size_t at=0;at<source[i].second;){auto amount=std::min<std::size_t>(16384,source[i].second-at);auto received=::read(file,static_cast<std::uint8_t*>(cache.data[i])+at,amount);if(received<=0){ok=false;break;}at+=received;delay(1);}
  ::close(file);
  Serial.printf("[places-bench] sd_cache_file=%u read_us=%llu bytes=%u\n",i,static_cast<unsigned long long>(esp_timer_get_time()-started),static_cast<unsigned>(source[i].second));
  if(!ok||std::memcmp(source[i].first,cache.data[i],source[i].second)!=0){Serial.println("[places-bench] failed=cache_integrity");return;}
 }
 Serial.printf("[places-bench] cached psram_free=%u internal_free=%u\n",heap_caps_get_free_size(MALLOC_CAP_SPIRAM),heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT));
 const std::vector<PlaceSearch::Asset> original{airports,cities},cached{{static_cast<const std::uint8_t*>(cache.data[0]),airports.second},{static_cast<const std::uint8_t*>(cache.data[1]),cities.second}};
 const char* queries[]={"roggwil","LAX","zzzz-no-such-place"};
 for(unsigned query=0;query<3;++query){
  std::array<std::string,2> results;
  for(unsigned pass=0;pass<2;++pass){const auto mode=(query%2)?1-pass:pass;PlaceSearch search;
   if(!search.begin(queries[query],mode?cached:original)){Serial.println("[places-bench] failed=query_begin");return;}
   Serial.printf("[places-bench] running query=%u cached=%u\n",query,mode);const auto started=esp_timer_get_time();
   while(!search.step(16384)){delay(1);}
   if(search.failed()){Serial.println("[places-bench] failed=query_search");return;}results[mode]=search.result();
   Serial.printf("[places-bench] result query=%u cached=%u search_us=%llu bytes=%u\n",query,mode,static_cast<unsigned long long>(esp_timer_get_time()-started),static_cast<unsigned>(results[mode].size()));
  }
  if(results[0]!=results[1]){Serial.println("[places-bench] failed=query_mismatch");return;}
 }
 Serial.println("[places-bench] complete identical=1 sd_reads_during_search=0");
}
} // namespace planeslate::esp
#endif
