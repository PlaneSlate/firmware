#pragma once
#include "planeslate/ogn.hpp"

namespace planeslate::esp {
void configure_ogn(const OgnSettings&,std::optional<Position>,bool online);
std::shared_ptr<const std::vector<Aircraft>> read_ogn(const OgnSettings&,std::optional<Position>);
OgnStatus ogn_status();
std::optional<Aircraft> ogn_day_identity(std::string_view key);
}
