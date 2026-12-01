/************************************************************************************
 *  ESP32 + GC9A01 round gauge
 *
 *  Watch-style dashboard (RPM, engine temperature, battery voltage, ride time)
 *  with an SNTP-synced clock, drawn with LVGL 9 through TFT_eSPI.
 *
 *  Setup:
 *    - Copy secrets.example.h to secrets.h and set your WiFi details.
 *    - Board: "ESP32 Dev Module", Partition Scheme: "Huge APP (3MB No OTA/1MB SPIFFS)".
 *      The default 1.3 MB app partition is too small for LVGL + WiFi + the embedded font.
 *    - Display pins and SPI speed: libraries/TFT_eSPI/User_Setups/Setup200_GC9A01.h
 *    - LVGL options: libraries/lv_conf.h (needs LV_USE_TFT_ESPI 1 and LV_USE_TINY_TTF 1)
 ************************************************************************************/
#include <lvgl.h>

#include "config.h"
#include "src/dashboard.h"
#include "src/network_time.h"

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "secrets.h not found: copy secrets.example.h to secrets.h and set your WiFi details"
#endif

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

    // Placeholder values until real sensors are connected.
    dashboard::setRpm(3000);
    dashboard::setEngineTemp(90);
    dashboard::setBatteryVoltage(13.2f);
    dashboard::setRideTime(0);

    // Draw now so the screen isn't left showing random pixels while WiFi connects.
    lv_refr_now(nullptr);

    network_time::begin(WIFI_SSID, WIFI_PASSWORD, config::kTimeZone, config::kNtpServer);
}

void loop() {
    network_time::update();
    dashboard::setWifiConnected(network_time::isConnected());

    struct tm now;
    if (network_time::now(now)) dashboard::setTime(now);  // Only redraws when the minute changes

    dashboard::setRideTime(millis() / 1000);

    lv_timer_handler();
    delay(config::kLoopDelayMs);
}
