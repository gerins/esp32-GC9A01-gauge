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

// Watchdog: if the main loop (screen + data) stops running for this long, the ESP32 reboots
// automatically instead of staying frozen. Normal loops take a few ms, a full redraw ~50 ms.
constexpr uint32_t kWatchdogTimeoutMs = 5000;

// Startup sweep: every gauge rises to full and falls back to empty when powered on,
// like a car's instrument cluster. Total duration; 0 = no sweep.
constexpr uint32_t kStartupSweepMs = 2000;

/************************************************************************************
 *            Firmware update over WiFi (details in secrets.h)
 ************************************************************************************/
// At every start, try the update WiFi for this long. If it connects, the gauge shows the
// update page address instead of the dashboard. 0 = never look for WiFi.
constexpr uint32_t kUpdateWifiTimeoutMs = 5000;
constexpr const char *kUpdateHostname = "gauge";  // Page also at http://gauge.local

/************************************************************************************
 *            Data source
 ************************************************************************************/
// true = always animated fake values, no car needed. false = read the car through the ELM327 adapter.
constexpr bool kDemoMode = false;

// If the adapter hasn't answered for this long, show demo values (Bluetooth icon keeps pulsing) while the
// OBD task keeps retrying in the background. Real data takes over as soon as it connects.
// 0 = never fall back.
constexpr uint32_t kDemoFallbackMs = 15000;

/************************************************************************************
 *            OBD2 adapter (ELM327)
 ************************************************************************************/
// 0 = WiFi ELM327 (the ESP32 joins the adapter's own WiFi network)
// 1 = Bluetooth Classic ELM327 (v1.5 recommended; BLE-only adapters are not supported)
#define OBD_USE_BLUETOOTH 1

// WiFi adapters: most cheap ones use these defaults. Check the network name on your phone.
constexpr const char *kObdWifiSsid = "WiFi_OBDII";
constexpr const char *kObdWifiPassword = "";
constexpr const char *kObdHost = "192.168.0.10";
constexpr uint16_t kObdPort = 35000;

// Bluetooth adapters: the name shown when pairing on a phone, and its PIN (usually 1234 or 0000).
constexpr const char *kObdBluetoothName = "OBDII";
constexpr const char *kObdBluetoothPin = "1234";

// Ask the ELM327 to reply as soon as the first answer arrives (faster). Some poor-quality
// clones don't support this; set to false if every reading shows "--" or 0.
constexpr bool kObdExpectSingleReply = true;

/************************************************************************************
 *            Fuel consumption estimate
 *  Calculated from MAP, intake air temperature and RPM ("speed-density"), since the car
 *  has no fuel-rate PID. Calibrate kVolumetricEfficiency against a real fill-up:
 *  if the gauge says more fuel than you actually used, lower it; if less, raise it.
 ************************************************************************************/
constexpr float kEngineDisplacementL = 1.495f;   // Hyundai Accent 1.5 SOHC
constexpr float kVolumetricEfficiency = 0.80f;   // How fully the cylinders fill (0.75-0.90 typical)
constexpr float kAirFuelRatio = 14.7f;           // Petrol, stoichiometric
constexpr float kFuelDensityGramsPerL = 740;     // Petrol
constexpr float kShowKmPerLAboveKmh = 5;         // Below this speed, show L/h instead of km/L

/************************************************************************************
 *            Display smoothing
 *  Values glide toward each new reading instead of jumping. Larger = smoother but laggier.
 ************************************************************************************/
constexpr float kRpmSmoothingMs = 120;
constexpr float kOtherSmoothingMs = 400;
constexpr int32_t kRpmDisplayStep = 50;  // Round the big RPM number to this, so digits don't flicker

/************************************************************************************
 *            Gauge ranges (value at empty arc .. value at full arc)
 *  Tune these to your engine.
 ************************************************************************************/
constexpr int32_t kRpmRedline = 6500;  // Big RPM number turns red at or above this

constexpr float kLoadMin = 0, kLoadMax = 100;              // %
constexpr float kTimingMin = -10, kTimingMax = 40;         // degrees
constexpr float kCoolantMin = 20, kCoolantMax = 120;
// Tick marks on the coolant arc: between them is the engine's optimum range.
constexpr float kCoolantOptimumLow = 78;   // Thermostat starts opening
constexpr float kCoolantOptimumHigh = 95;  // Upper end of normal (radiator fan territory)       // C
constexpr float kIntakeAirMin = 0, kIntakeAirMax = 80;     // C
constexpr float kVoltMin = 10, kVoltMax = 15;              // V
constexpr float kMapMin = 0, kMapMax = 105;                // kPa; use ~250 for a turbo engine
constexpr float kThrottleMin = 0, kThrottleMax = 100;      // %

}  // namespace config
