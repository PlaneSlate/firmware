#pragma once
#include "ports.hpp"
namespace planeslate::esp {
bool start_board_io();
bool expander_output(std::uint8_t mask,std::uint8_t high);
ports::Display& board_display();
ports::Touch& board_touch();
bool start_board_touch();
const std::string& display_status();
} // namespace planeslate::esp
