#pragma once
#include "planeslate/services.hpp"
namespace planeslate {
struct ContentChangeCount { unsigned added=0,changed=0,removed=0; };
// Category order matches the immutable inventory: registrations, airlines,
// logos, liveries, aircraft. An unknown installed baseline has no exact counts.
struct ContentRelease {
    std::string version,url,checksum;
    unsigned sequence=0;
    std::size_t bytes=0;
    bool has_changes=false;
    std::array<ContentChangeCount,5> changes{};
};
bool content_update_manifest(const std::string&,const std::string& product,
    const std::string& installed_version,unsigned installed_sequence,
    bool confirmed_first_install,ContentRelease&,bool plus_assets=false);
}
