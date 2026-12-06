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

// Watchdog: if the main loop (screen + data) or the cruise control task stops running for this
// long, the ESP32 reboots automatically (and the servo returns to idle on start) instead of
// staying frozen. Normal loops take a few ms, a full redraw ~50 ms.
constexpr uint32_t kWatchdogTimeoutMs = 3000;

// Startup sweep: every gauge rises to full and falls back to empty when powered on,
// like a car's instrument cluster. Total duration; 0 = no sweep.
constexpr uint32_t kStartupSweepMs = 2000;

/************************************************************************************
 *            Cruise control (servo on the throttle)
 *  Pins are fixed by the existing cruise control wiring. The display uses 13/14/26/27.
 ************************************************************************************/
constexpr bool kCruiseEnabled = true;  // false = servo, encoder and brake are not used at all

constexpr uint8_t kPinEncoderClk = 18;
constexpr uint8_t kPinEncoderDt = 19;
constexpr uint8_t kPinEncoderButton = 21;  // To GND when pressed (internal pull-up)
constexpr uint8_t kPinBrake = 22;          // From the 12 V brake light via a divider to 3.3 V; LOW = brake pressed
constexpr uint8_t kPinServo = 23;          // Servo PWM signal

constexpr int kServoMin = 50;              // Servo travel limits (degrees)
constexpr int kServoMax = 178;
constexpr int kServoIdleDefault = 86;      // Idle position until one is saved with a 4 s button hold
constexpr int kServoStepDegrees = 2;       // Per encoder click
constexpr int kServoPulseMinUs = 500;      // Servo pulse width range
constexpr int kServoPulseMaxUs = 2400;

constexpr uint32_t kBrakeDebounceMs = 250;   // Brake must read pressed this long before releasing cruise
constexpr uint32_t kBrakeCooldownMs = 800;   // Ignore repeat brake triggers within this time
constexpr uint32_t kShortPressMinMs = 50;    // Press from this up to kSaveIdleHoldMs: release cruise, or resume it
constexpr uint32_t kSaveIdleHoldMs = 4000;   // Hold this long: save the current position as idle
constexpr uint32_t kIdleSavedNoticeMs = 2000;  // How long "IDLE SAVED" shows on the gauge

/************************************************************************************
 *            Firmware update over WiFi (details in secrets.h)
 ************************************************************************************/
// At every start, try the update WiFi for this long. If it connects, the gauge shows the
// update page address instead of the dashboard. 0 = never look for WiFi.
constexpr uint32_t kUpdateWifiTimeoutMs = 5000;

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
// The adapter's Bluetooth address, tried first. Connecting by address is fast and works with
// adapters that don't send their name while scanning (many cheap ELM327s). "" = none.
constexpr const char *kObdBluetoothAddress = "00:1D:A5:08:26:F5";

// Auto-detect: if the address above (or the last remembered one) fails 3 times in a row, scan and
// connect to a device named kObdBluetoothName, or else one whose address starts with
// kObdAddressPrefix (the chip maker code most ELM327 clones share). The first address that works
// is remembered in flash and tried first from then on, so a new adapter needs no code change.
constexpr bool kObdAutoDetect = true;
constexpr const char *kObdAddressPrefix = "00:1D:A5";
constexpr uint32_t kObdScanMs = 8000;  // How long each scan listens
// false = plain Bluetooth link. Many ELM327 clones (including this adapter) hang up on an
// encrypted/authenticated connection request and only accept a plain one.
constexpr bool kObdBluetoothSecure = false;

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

constexpr float kFuelTrimRange = 10;  // %: fuel trim ring is centred on 0 and full at -10 / +10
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
