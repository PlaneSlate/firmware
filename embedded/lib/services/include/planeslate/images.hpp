#pragma once
#include "planeslate/services.hpp"
#include <functional>
namespace planeslate {
// Immutable once published. Pixels are straight-alpha 0xRRGGBBAA.
struct Image {
    unsigned width=0,height=0;
    std::unique_ptr<std::uint32_t[]> pixels;
};
std::shared_ptr<Image> allocate_image(unsigned width,unsigned height,bool landscape=false);
std::shared_ptr<const Image> decode_png(Files&,const LiveryResult&,unsigned max_width,unsigned max_height,
                                      const std::function<bool()>& current={}, bool allow_palette=false);
// The inline PNG belongs to a verified catalog record.
std::shared_ptr<const Image> decode_catalog_logo(std::string_view base64);
// Bounded PNG already received over the verified provider connection.
std::shared_ptr<const Image> decode_network_tile(std::string bytes,unsigned size);
// Invalid overrides cannot hide an otherwise usable standard/operator/master PNG.
enum class LiveryArtwork { allow_generic, exact_only };
std::shared_ptr<const Image> decode_livery(Files&,LiveryLibrary&,const Aircraft&,Layout,LiveryResult&,
                                         unsigned max_width,unsigned max_height,const std::function<bool()>& current,
                                         LiveryArtwork artwork=LiveryArtwork::allow_generic);
struct LiveryMeasurement {std::uint64_t lookup_us=0,decode_us=0;std::size_t lookup_bytes=0,decode_bytes=0,cache_bytes=0;std::string pixels;};
struct LiveryComparison {LiveryMeasurement baseline,indexed;std::uint64_t warmup_us=0;bool identical=false;};
LiveryComparison compare_livery(Files&,const Aircraft&,Layout,const std::function<bool()>& current);
}
