#if defined(PLANESLATE_MICRO_480)
// Compile the pinned RGB driver into this target so the SDK archive's original
// implementation is not linked. The 1.85-inch Micro and P4 builds keep the SDK.
#include <micro_480_rgb/esp_lcd_panel_rgb.inc>
#endif
