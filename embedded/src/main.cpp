#include "esp_mini_diagnostics.hpp"
#include "esp_heap_diagnostics.hpp"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include "product.hpp"
#include "planeslate/clock_settings.hpp"
#include "planeslate/reference_mappings.hpp"
#include "esp_services.hpp"
#include "esp_setup.hpp"
#include "esp_live.hpp"
#include "esp_ui.hpp"
#include "esp_firmware_update.hpp"
#include "planeslate/firmware_identity.hpp"

#if defined(PLANESLATE_PLUS)
// The landscape tracking and route renderer exhausted the 12 KiB loop stack.
SET_LOOP_TASK_STACK_SIZE(16 * 1024)
#elif defined(PLANESLATE_MICRO) || defined(PLANESLATE_MINI)
// Round route/detail rendering also exceeds the default 8 KiB on Micro.
// Its captured stack-watchpoint panic left only 16 bytes above the stack base.
SET_LOOP_TASK_STACK_SIZE(12 * 1024)
#endif

namespace {
planeslate::Navigation navigation;
planeslate::esp::SettingsFiles settings_files;
planeslate::AtomicStore settings_records(settings_files);
planeslate::SettingsStore settings_store(settings_records);
planeslate::Settings settings;
}

void setup() {
#if defined(PLANESLATE_MINI) || defined(PLANESLATE_PLUS)
    // Preserve internal RAM for the radio, bus DMA and explicit task stacks.
    // Retained small catalog/cache allocations must prefer PSRAM as well.
    // Plus catalog growth otherwise starves Hosted Wi-Fi of internal DMA memory.
    if(psramFound())heap_caps_malloc_extmem_enable(0);
#elif defined(PLANESLATE_MICRO) && !defined(PLANESLATE_MICRO_480) && !defined(PLANESLATE_MICRO_466)
    // Retain the Micro memory fix validated on the user's 1.1.6-test.1:
    // small persistent catalog/cache allocations must also prefer PSRAM.
    // Internal/DMA allocations retain their explicit capability constraints.
    if(psramFound())heap_caps_malloc_extmem_enable(0);
#endif
    // Hold a complete bounded USB packet while display rendering occupies the UI task.
    Serial.setRxBufferSize(16384);
    Serial.begin(115200);
    planeslate::esp::start_heap_diagnostics();
    if(!planeslate::esp::configure_tls_memory())Serial.println("[tls-memory] External TLS allocator unavailable");
    Serial.printf("\n%s (%s) — local display development 0.9.3\n", planeslate::product.name, planeslate::product.id);
    Serial.printf("Native layout: %ux%u; mapping entries: %u airlines, %u types\n",
        planeslate::product.width, planeslate::product.height,
        static_cast<unsigned>(planeslate::reference::mappings.airline_count),
        static_cast<unsigned>(planeslate::reference::mappings.type_count));
    const auto saved = settings_files.begin() ? settings_store.load(settings) : planeslate::ReadStatus::error;
    const auto clock_style=planeslate::supported_clock_style(settings.clock_style,planeslate::product.width);
    if(settings.clock_style!=clock_style){settings.clock_style=clock_style;if(saved==planeslate::ReadStatus::ok)settings_store.save(settings);}
#if defined(PLANESLATE_PLUS)
    if(saved==planeslate::ReadStatus::missing){settings.screen_seconds={{12,12,12}};settings.tracking_screen_seconds={{12,12,12}};settings.sky_enabled=true;}
#endif
    Serial.println(saved == planeslate::ReadStatus::ok ? "Local settings loaded." :
        saved == planeslate::ReadStatus::missing ? "First setup is required." : "Local settings storage error; saved data was not reset.");
    navigation.auto_rotate = settings.auto_rotate;
    for (unsigned page = 0; page < 3; ++page) navigation.set_duration(page, settings.screen_seconds[page]);
    Serial.println("Provider, daily storage and local livery services are compiled and host-tested.");
#if defined(PLANESLATE_PLUS)
    // Display bring-up must be visible even when the C6 radio is unavailable.
    const bool display_ready=planeslate::esp::start_ui();
    Serial.printf("[plus-startup] display_ready=%u; starting local setup\n",display_ready);
#endif
    planeslate::esp::start_setup(settings_store, settings, saved, planeslate::product, static_cast<planeslate::Millis>(esp_timer_get_time() / 1000));
#if !defined(PLANESLATE_PLUS)
    const bool display_ready=planeslate::esp::start_ui();
#endif
    const bool worker_ready=planeslate::esp::start_live_data();
    planeslate::esp::firmware_boot_health(saved!=planeslate::ReadStatus::error&&display_ready&&worker_ready&&planeslate::esp::setup_ready());
    planeslate::esp::mini_diag::start();
    Serial.println(planeslate::compiled_firmware_identity);
#if defined(PLANESLATE_PLUS_P4_V13) || defined(PLANESLATE_MICRO_466) || defined(PLANESLATE_MICRO_240)
    Serial.println(planeslate::compiled_firmware_hardware);
#endif
    Serial.println("Development build: local display/touch adapters enabled, not physically validated.");
}

void loop() {
    using namespace planeslate::esp;
    mini_diag::mark(mini_diag::Lane::main,mini_diag::Phase::setup);
    planeslate::esp::tick_firmware_health();
    planeslate::esp::tick_heap_diagnostics();
    const auto now = static_cast<planeslate::Millis>(esp_timer_get_time() / 1000);
    planeslate::esp::tick_setup(now);
    mini_diag::mark(mini_diag::Lane::main,mini_diag::Phase::ui);
    planeslate::esp::tick_ui(settings, settings_store, navigation, now);
    const auto& exploration=planeslate::esp::map_exploration();
    mini_diag::mark(mini_diag::Lane::main,mini_diag::Phase::live);
    planeslate::esp::tick_live_data(settings, navigation, planeslate::product, now,
        exploration.exploring()&&navigation.mode==planeslate::Mode::local?std::optional<planeslate::Position>{exploration.center()}:std::nullopt,exploration.radius(),planeslate::esp::selected_airport_id());
    mini_diag::mark(mini_diag::Lane::main,mini_diag::Phase::navigation);
    navigation.tick(now);
    mini_diag::mark(mini_diag::Lane::main,mini_diag::Phase::idle);
    delay(1);
}
