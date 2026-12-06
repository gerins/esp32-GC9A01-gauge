/************************************************************************************
 *  ESP32 + GC9A01 round engine gauge
 *
 *  Watch-style dashboard for OBD2 engine data (RPM, load, timing advance, coolant,
 *  intake air, battery voltage, MAP, throttle), drawn with LVGL 9 through TFT_eSPI.
 *  Data comes from an ELM327 adapter (WiFi or Bluetooth), or from animated fake values
 *  when demo values are switched on (web page setting, default from config.h).
 *
 *  Setup:
 *    - Board: "ESP32 Dev Module", Partition Scheme: "Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)"
 *      (two app slots, needed for updates over WiFi).
 *    - Copy secrets.example.h to secrets.h: WiFi used for updates.
 *    - OBD adapter type and network/Bluetooth name: config.h
 *    - Display pins and SPI speed: libraries/TFT_eSPI/User_Setups/Setup200_GC9A01.h
 *    - LVGL options: libraries/lv_conf.h (needs LV_USE_TFT_ESPI 1)
 ************************************************************************************/
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <lvgl.h>

#include "config.h"
#include "src/cruise.h"
#include "src/dashboard.h"
#include "src/demo_data.h"
#include "src/fuel.h"
#include "src/obd/obd_reader.h"
#include "src/smoothing.h"
#include "src/theme.h"
#include "src/update_mode.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "secrets.h not found: copy secrets.example.h to secrets.h and fill in your details"
#endif

#if !LV_USE_TFT_ESPI
#error "Set LV_USE_TFT_ESPI to 1 in lv_conf.h"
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
    lv_display_set_rotation(display, theme::lvglRotation());  // Saved from the web page (default 180°)
}

/************************************************************************************
 *            Watchdog
 ************************************************************************************/
// Subscribes the main loop to the ESP32 task watchdog. loop() must call esp_task_wdt_reset()
// at least every kWatchdogTimeoutMs, or the chip reboots (and logs why on the next start).
static void startWatchdog() {
    esp_task_wdt_config_t watchdog = {
        .timeout_ms = config::kWatchdogTimeoutMs,
        .idle_core_mask = 1 << 0,  // Also watch core 0's idle task (Bluetooth side), as Arduino does by default
        .trigger_panic = true,     // Reboot instead of only printing a warning
    };
    if (esp_task_wdt_reconfigure(&watchdog) != ESP_OK) esp_task_wdt_init(&watchdog);  // Not started yet: start it
    esp_task_wdt_add(nullptr);  // nullptr = the current task, which is the one running setup() and loop()
}

// Prints why the ESP32 last restarted, so a watchdog reboot or a power dip shows up on the Serial Monitor.
static void logResetReason() {
    const char *reason;
    switch (esp_reset_reason()) {
        case ESP_RST_POWERON: reason = "power on"; break;
        case ESP_RST_SW: reason = "software restart"; break;
        case ESP_RST_PANIC: reason = "crash (see the error printed before the reboot)"; break;
        case ESP_RST_TASK_WDT:
        case ESP_RST_INT_WDT:
        case ESP_RST_WDT: reason = "WATCHDOG: the screen loop froze and was restarted"; break;
        case ESP_RST_BROWNOUT: reason = "BROWNOUT: supply voltage dropped too low (check the 5 V supply)"; break;
        default: reason = "other"; break;
    }
    Serial.printf("Last reset: %s\n", reason);
}

/************************************************************************************
 *            Arduino entry points
 ************************************************************************************/
void setup() {
    Serial.begin(115200);
    // Watchdog first, so the cruise task is protected from its first run. setup() itself
    // takes well under the timeout.
    startWatchdog();
    // Throttle servo to idle before anything else, then start the cruise control task.
    cruise::begin();

    logResetReason();
    Serial.printf("LVGL v%d.%d.%d\n", lv_version_major(), lv_version_minor(), lv_version_patch());

    theme::load();  // Colours and rotation saved from the web page (defaults if none)
    initDisplay();
    dashboard::create(lv_screen_active());
    lv_refr_now(nullptr);  // Draw immediately instead of showing random pixels

    // Look for the update WiFi first. Bluetooth/OBD starts in loop() once that check is over,
    // because WiFi and Bluetooth together don't fit in RAM.
    update_mode::begin(WIFI_SSID, WIFI_PASSWORD);
}

// Real OBD data when the adapter is answering. If it hasn't answered for kDemoFallbackMs,
// demo values instead (the OBD task keeps retrying in the background meanwhile).
static VehicleData currentReading(uint32_t now) {
    const theme::DemoMode demoMode = theme::demoMode();  // Set on the web page, saved in flash
    if (demoMode == theme::DemoMode::Always) return makeDemoData(now);

    static uint32_t lastConnectedMs = 0;  // 0 = boot, so the timeout also covers the first connect
    const VehicleData real = obd::latest();
    if (real.obdConnected) {
        lastConnectedMs = now;
        return real;
    }

    const bool fallBack = demoMode == theme::DemoMode::WhenDisconnected && config::kDemoFallbackMs > 0 &&
                          now - lastConnectedMs >= config::kDemoFallbackMs;
    if (!fallBack) return real;

    VehicleData demo = makeDemoData(now);
    demo.obdConnecting = real.obdConnecting;        // Icon still shows the real link state:
    demo.adapterConnected = real.adapterConnected;  // pulsing = searching, orange = adapter, waiting for car
    return demo;
}

// Startup sweep: fills `out` with every gauge at the same position (empty -> full -> empty, eased)
// for kStartupSweepMs after the first frame. Returns false once the sweep is over.
static bool startupSweep(uint32_t now, VehicleData &out) {
    static uint32_t startMs = now;  // First call = first frame
    const uint32_t elapsed = now - startMs;
    if (config::kStartupSweepMs == 0 || elapsed >= config::kStartupSweepMs) return false;

    const float t = static_cast<float>(elapsed) / config::kStartupSweepMs;  // 0..1
    const float upDown = t < 0.5f ? t * 2 : (1 - t) * 2;                     // 0 -> 1 -> 0
    const float f = 0.5f - 0.5f * cosf(upDown * PI);                         // Ease in and out
    auto at = [f](float min, float max) { return min + f * (max - min); };

    out = VehicleData{};
    out.rpm = lroundf(at(0, config::kRpmRedline));
    out.fuelTrim = at(0, config::kFuelTrimRange);  // Ring fills from the top toward full lean
    out.timingAdvance = at(config::kTimingMin, config::kTimingMax);
    out.coolantTemp = at(config::kCoolantMin, config::kCoolantMax);
    out.intakeAirTemp = at(config::kIntakeAirMin, config::kIntakeAirMax);
    out.batteryVoltage = at(config::kVoltMin, config::kVoltMax);
    out.manifoldPressure = at(config::kMapMin, config::kMapMax);
    out.throttle = at(config::kThrottleMin, config::kThrottleMax);
    return true;
}

void loop() {
    // ~30 frames per second. OBD readings arrive slower (RPM ~5/s on K-line), so values are
    // smoothed every frame to glide toward each new reading instead of jumping.
    static constexpr uint32_t kFrameMs = 33;
    static uint32_t lastFrameMs = 0;
    static VehicleDataSmoother smoother;

    esp_task_wdt_reset();  // "Still alive" for the watchdog; if loop() ever stops getting here, the ESP32 reboots

    // Startup WiFi check for firmware updates. In update mode the update screen replaces the
    // dashboard; otherwise Bluetooth/OBD starts as soon as the check is over and WiFi is off.
    update_mode::loop();
    cruise::setLocked(update_mode::isActive());  // No cruise while in update mode (firmware/colour page)
    static bool obdStarted = false;
    if (!obdStarted && update_mode::isDone()) {
        obdStarted = true;
        if (theme::demoMode() != theme::DemoMode::Always) obd::begin();
    }
    if (update_mode::isActive()) {
        lv_timer_handler();
        delay(config::kLoopDelayMs);
        return;
    }

    const uint32_t now = millis();
    if (now - lastFrameMs >= kFrameMs) {
        const float elapsed = static_cast<float>(now - lastFrameMs);
        lastFrameMs = now;

        dashboard::showWifiSearch(update_mode::isChecking());  // WiFi icon for the first seconds, then Bluetooth

        VehicleData reading = currentReading(now);

        // Cruise indicator: the real cruise control always wins. Only when it is idle and the
        // demo is running does the demo's simulated cruise show (display only, servo untouched).
        cruise::Status cruiseStatus = cruise::status();
        if (reading.isDemo && !cruiseStatus.engaged && !cruiseStatus.idleJustSaved) cruiseStatus = makeDemoCruiseStatus();
        dashboard::showCruise(cruiseStatus);

        reading.fuelRateLph = estimateFuelRateLph(reading);
        const VehicleData smoothed = smoother.update(reading, elapsed);  // Keeps running during the sweep

        VehicleData sweep;
        dashboard::show(startupSweep(now, sweep) ? sweep : smoothed);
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
