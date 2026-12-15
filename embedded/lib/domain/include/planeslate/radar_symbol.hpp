#pragma once
#include "planeslate/domain.hpp"
#include "planeslate/radar_categories.hpp"
namespace planeslate {
// -1 retains the established generic marker; heuristics never edit the catalog.
int radar_category(const Aircraft&);
}
