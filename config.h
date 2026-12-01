#pragma once

#include <stdint.h>

namespace config {

/************************************************************************************
 *            Display
 *  Pins and SPI speed are NOT set here. TFT_eSPI reads them from
 *  libraries/TFT_eSPI/User_Setups/Setup200_GC9A01.h
 ************************************************************************************/
constexpr int32_t kScreenWidth = 240;
constexpr int32_t kScreenHeight = 240;

// LVGL renders into this buffer in strips; 1/10 of the screen is a good RAM/speed trade-off.
constexpr uint32_t kDrawBufferPixels = kScreenWidth * kScreenHeight / 10;

// How often the main loop services LVGL.
constexpr uint32_t kLoopDelayMs = 5;

/************************************************************************************
 *            Time (ESP32 built-in SNTP)
 ************************************************************************************/
constexpr const char *kNtpServer = "pool.ntp.org";

// POSIX TZ string. "WIB-7" = Western Indonesia Time, UTC+7 (the sign is inverted in POSIX).
constexpr const char *kTimeZone = "WIB-7";

/************************************************************************************
 *            Gauge ranges (value at empty arc .. value at full arc)
 ************************************************************************************/
constexpr int32_t kRpmMax = 7000;

constexpr float kTempMin = 0;
constexpr float kTempMax = 120;  // Celsius

constexpr float kVoltMin = 10;  // A 12 V battery below ~10 V is effectively flat
constexpr float kVoltMax = 15;

constexpr uint32_t kRideGoalMinutes = 120;  // Bottom arc is full after this long

}  // namespace config
