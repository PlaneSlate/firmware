#pragma once
#include "planeslate/services.hpp"
namespace planeslate {
struct CatalogRelease {
    std::string version,url,checksum;
    unsigned sequence=0;
    std::size_t bytes=0;
};
// Validate the independent data feed before any network package or SD write.
bool catalog_update_manifest(const std::string&,const std::string& product,
                             unsigned minimum_sequence,CatalogRelease&);
}
