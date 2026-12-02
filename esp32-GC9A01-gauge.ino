/************************************************************************************
 *  ESP32 + GC9A01 round engine gauge
 *
 *  Watch-style dashboard for OBD2 engine data (RPM, load, timing advance, coolant,
 *  intake air, battery voltage, MAP, throttle), drawn with LVGL 9 through TFT_eSPI.
 *  Until OBD reading is added, config::kDemoMode shows animated fake values.
 *
 *  Setup:
 *    - Board: "ESP32 Dev Module", Partition Scheme: "Huge APP (3MB No OTA/1MB SPIFFS)".
 *    - Display pins and SPI speed: libraries/TFT_eSPI/User_Setups/Setup200_GC9A01.h
 *    - LVGL options: libraries/lv_conf.h (needs LV_USE_TFT_ESPI 1 and LV_USE_TINY_TTF 1)
 ************************************************************************************/
#include <lvgl.h>

#include "config.h"
#include "src/dashboard.h"
#include "src/demo_data.h"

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
}

void loop() {
    // Update the data about 20 times a second, roughly what an OBD2 link can deliver.
    static uint32_t lastDataMs = 0;
    if (millis() - lastDataMs >= 50) {
        lastDataMs = millis();
        if (config::kDemoMode) {
            dashboard::show(makeDemoData(lastDataMs));
        }
        // TODO: else read the values from the OBD2 adapter into a VehicleData and show it.
    }

    lv_timer_handler();
    delay(config::kLoopDelayMs);
}
