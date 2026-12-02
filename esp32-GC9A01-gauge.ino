/************************************************************************************
 *  ESP32 + GC9A01 round engine gauge
 *
 *  Watch-style dashboard for OBD2 engine data (RPM, load, timing advance, coolant,
 *  intake air, battery voltage, MAP, throttle), drawn with LVGL 9 through TFT_eSPI.
 *  Data comes from an ELM327 adapter (WiFi or Bluetooth), or from animated fake values
 *  when config::kDemoMode is true.
 *
 *  Setup:
 *    - Board: "ESP32 Dev Module", Partition Scheme: "Huge APP (3MB No OTA/1MB SPIFFS)".
 *    - OBD adapter type and network/Bluetooth name: config.h
 *    - Display pins and SPI speed: libraries/TFT_eSPI/User_Setups/Setup200_GC9A01.h
 *    - LVGL options: libraries/lv_conf.h (needs LV_USE_TFT_ESPI 1 and LV_USE_TINY_TTF 1)
 ************************************************************************************/
#include <lvgl.h>

#include "config.h"
#include "src/dashboard.h"
#include "src/demo_data.h"
#include "src/fuel.h"
#include "src/obd/obd_reader.h"
#include "src/smoothing.h"

#if !LV_USE_TFT_ESPI || !LV_USE_TINY_TTF
#error "Set LV_USE_TFT_ESPI and LV_USE_TINY_TTF to 1 in lv_conf.h"
#endif

/************************************************************************************
 *            Display
 ************************************************************************************/
// LVGL needs the draw buffer aligned to LV_DRAW_BUF_ALIGN bytes.
alignas(LV_DRAW_BUF_ALIGN) static uint8_t drawBuffer[config::kDrawBufferPixels * (LV_COLOR_DEPTH / 8)];

static uint32_t tickSource() { return millis(); }

#if LV_USE_LOG
static void logToSerial(lv_log_level_t level, const char *message) {
    LV_UNUSED(level);
    Serial.print(message);
}
#endif

static void initDisplay() {
    lv_init();
    lv_tick_set_cb(tickSource);
#if LV_USE_LOG
    lv_log_register_print_cb(logToSerial);
#endif

    lv_display_t *display = lv_tft_espi_create(config::kScreenWidth, config::kScreenHeight, drawBuffer, sizeof(drawBuffer));
    lv_display_set_rotation(display, LV_DISPLAY_ROTATION_180);
}

/************************************************************************************
 *            Arduino entry points
 ************************************************************************************/
void setup() {
    Serial.begin(115200);
    Serial.printf("LVGL v%d.%d.%d\n", lv_version_major(), lv_version_minor(), lv_version_patch());

    initDisplay();
    dashboard::create(lv_screen_active());
    lv_refr_now(nullptr);  // Draw immediately instead of showing random pixels

    if (!config::kDemoMode) obd::begin();  // Starts the background OBD task
}

// Real OBD data when the adapter is answering. If it hasn't answered for kDemoFallbackMs,
// demo values instead (the OBD task keeps retrying in the background meanwhile).
static VehicleData currentReading(uint32_t now) {
    if (config::kDemoMode) return makeDemoData(now);

    static uint32_t lastConnectedMs = 0;  // 0 = boot, so the timeout also covers the first connect
    const VehicleData real = obd::latest();
    if (real.obdConnected) {
        lastConnectedMs = now;
        return real;
    }

    const bool fallBack = config::kDemoFallbackMs > 0 && now - lastConnectedMs >= config::kDemoFallbackMs;
    if (!fallBack) return real;

    VehicleData demo = makeDemoData(now);
    demo.obdConnecting = real.obdConnecting;  // Icon keeps pulsing: still retrying in the background
    return demo;
}

void loop() {
    // ~30 frames per second. OBD readings arrive slower (RPM ~5/s on K-line), so values are
    // smoothed every frame to glide toward each new reading instead of jumping.
    static constexpr uint32_t kFrameMs = 33;
    static uint32_t lastFrameMs = 0;
    static VehicleDataSmoother smoother;

    const uint32_t now = millis();
    if (now - lastFrameMs >= kFrameMs) {
        const float elapsed = static_cast<float>(now - lastFrameMs);
        lastFrameMs = now;

        VehicleData reading = currentReading(now);
        reading.fuelRateLph = estimateFuelRateLph(reading);
        dashboard::show(smoother.update(reading, elapsed));
    }

    // Memory report on the Serial Monitor (115200 baud) every 5 s. If "largest block" or
    // "lowest ever" gets near zero, the gauge is running out of RAM.
    static uint32_t lastMemoryLogMs = 0;
    if (now - lastMemoryLogMs >= 5000) {
        lastMemoryLogMs = now;
        Serial.printf("RAM: free %u, largest block %u, lowest ever %u bytes\n", ESP.getFreeHeap(), ESP.getMaxAllocHeap(), ESP.getMinFreeHeap());
    }

    lv_timer_handler();
    delay(config::kLoopDelayMs);
}
