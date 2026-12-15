#pragma once
namespace planeslate {
struct LookFamily {const char* code;const char* types;};
inline constexpr LookFamily look_families[]{
    {"A220","|BCS1|BCS3|"},
    {"A320","|A19N|A20N|A21N|A318|A319|A320|A321|"},
    {"A330","|A332|A333|A337|A338|A339|"},
    {"A340","|A342|A343|A345|A346|"},
    {"A350","|A359|A35K|"},
    {"A380","|A388|"},
    {"B737","|B37M|B38M|B39M|B3XM|B732|B733|B734|B735|B736|B737|B738|B739|"},
    {"B747","|B741|B742|B743|B744|B748|B74R|B74S|"},
    {"B757","|B752|B753|"},
    {"B767","|B762|B763|B764|"},
    {"B777","|B772|B773|B778|B779|B77L|B77W|"},
    {"B787","|B788|B789|B78X|"},
};
}
