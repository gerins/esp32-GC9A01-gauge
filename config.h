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
 *            Data source
 ************************************************************************************/
// true = animated fake values (no car needed). Set to false once OBD reading is added.
constexpr bool kDemoMode = true;

/************************************************************************************
 *            Gauge ranges (value at empty arc .. value at full arc)
 *  Tune these to your engine.
 ************************************************************************************/
constexpr int32_t kRpmRedline = 6500;  // Big RPM number turns red at or above this

constexpr float kLoadMin = 0, kLoadMax = 100;              // %
constexpr float kTimingMin = -10, kTimingMax = 40;         // degrees
constexpr float kCoolantMin = 40, kCoolantMax = 120;       // C
constexpr float kIntakeAirMin = 0, kIntakeAirMax = 80;     // C
constexpr float kVoltMin = 10, kVoltMax = 15;              // V
constexpr float kMapMin = 0, kMapMax = 105;                // kPa; use ~250 for a turbo engine
constexpr float kThrottleMin = 0, kThrottleMax = 100;      // %

}  // namespace config
