#pragma once
#include "planeslate/images.hpp"
namespace planeslate {
// Explicit Plus-only asset family. Never substitutes a wordmark or another
// carrier when an ICAO tail is absent. Existing Micro/Mini paths stay disabled.
std::shared_ptr<const Image> load_airline_tail(Files&,const std::string& icao,LiveryResult&,const std::function<bool()>& current={},LiveryLibrary* library=nullptr);
}
