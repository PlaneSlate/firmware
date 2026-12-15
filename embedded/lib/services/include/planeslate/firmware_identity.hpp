#pragma once
#if defined(PLANESLATE_MICRO_466) || defined(PLANESLATE_MICRO_240)
#ifndef PLANESLATE_FIRMWARE_VERSION
#define PLANESLATE_FIRMWARE_VERSION "0.1.0-preview.1"
#endif
#ifndef PLANESLATE_FIRMWARE_SEQUENCE
#define PLANESLATE_FIRMWARE_SEQUENCE 1
#endif
#endif
#if defined(PLANESLATE_PLUS)
#ifndef PLANESLATE_FIRMWARE_VERSION
#define PLANESLATE_FIRMWARE_VERSION "1.0.6"
#endif
#ifndef PLANESLATE_FIRMWARE_SEQUENCE
#define PLANESLATE_FIRMWARE_SEQUENCE 132
#endif
#endif
#if defined(PLANESLATE_MICRO_480)
#ifndef PLANESLATE_FIRMWARE_VERSION
#define PLANESLATE_FIRMWARE_VERSION "1.1.9"
#endif
#ifndef PLANESLATE_FIRMWARE_SEQUENCE
#define PLANESLATE_FIRMWARE_SEQUENCE 92
#endif
#endif
#if defined(PLANESLATE_MINI)
#ifndef PLANESLATE_FIRMWARE_VERSION
#define PLANESLATE_FIRMWARE_VERSION "1.1.10"
#endif
#ifndef PLANESLATE_FIRMWARE_SEQUENCE
#define PLANESLATE_FIRMWARE_SEQUENCE 93
#endif
#endif
#ifndef PLANESLATE_FIRMWARE_VERSION
#define PLANESLATE_FIRMWARE_VERSION "1.1.9"
#endif
#ifndef PLANESLATE_FIRMWARE_SEQUENCE
#define PLANESLATE_FIRMWARE_SEQUENCE 92
#endif
#define PLANESLATE_STRINGIFY_INNER(x) #x
#define PLANESLATE_STRINGIFY(x) PLANESLATE_STRINGIFY_INNER(x)
#if defined(PLANESLATE_PLUS)
#define PLANESLATE_FIRMWARE_PRODUCT "plus_1280"
#elif defined(PLANESLATE_MINI)
#define PLANESLATE_FIRMWARE_PRODUCT "mini_800"
#elif defined(PLANESLATE_MICRO_480)
#define PLANESLATE_FIRMWARE_PRODUCT "micro_480"
#elif defined(PLANESLATE_MICRO_466)
#define PLANESLATE_FIRMWARE_PRODUCT "micro_466"
#elif defined(PLANESLATE_MICRO_240)
#define PLANESLATE_FIRMWARE_PRODUCT "micro_240"
#else
#define PLANESLATE_FIRMWARE_PRODUCT "micro_360"
#endif
namespace planeslate {
inline constexpr const char* firmware_version=PLANESLATE_FIRMWARE_VERSION;
inline constexpr unsigned firmware_sequence=PLANESLATE_FIRMWARE_SEQUENCE;
inline constexpr char compiled_firmware_identity[]="PlaneSlateFirmware:" PLANESLATE_FIRMWARE_PRODUCT ":" PLANESLATE_FIRMWARE_VERSION ":" PLANESLATE_STRINGIFY(PLANESLATE_FIRMWARE_SEQUENCE) ":";
#if defined(PLANESLATE_PLUS_P4_V13)
inline constexpr char compiled_firmware_hardware[]="PlaneSlateHardware:plus_1280:esp32p4:103:";
#elif defined(PLANESLATE_MINI_P4_V13)
inline constexpr char compiled_firmware_hardware[]="PlaneSlateHardware:mini_800:esp32p4:103:";
#elif defined(PLANESLATE_MICRO_466_WAVESHARE)
inline constexpr char compiled_firmware_hardware[]="PlaneSlateHardware:micro_466:waveshare-sku31261:";
#elif defined(PLANESLATE_MICRO_466)
inline constexpr char compiled_firmware_hardware[]="PlaneSlateHardware:micro_466:lilygo-h741-01:";
#elif defined(PLANESLATE_MICRO_240)
inline constexpr char compiled_firmware_hardware[]="PlaneSlateHardware:micro_240:spotpear-box-touch-n16r8:";
#endif
}
