#pragma once

#include "../vehicle_data.h"

// Reads engine data from an ELM327 adapter (WiFi or Bluetooth, see config.h) in a background
// FreeRTOS task, so slow K-line replies never freeze the screen.
//
// Polling priority (K-line manages roughly 8-12 requests per second in total):
//   - RPM ............................ every other request (~5 per second)
//   - Throttle, MAP .................. about 1-2 per second each
//   - Coolant, intake air, timing, load  about every 1-2 seconds each
//   - Battery voltage (ELM327 "ATRV") once per second; measured by the adapter, no K-line time
//   - Trouble codes .................. every 10 seconds
namespace obd {

void begin();

// Latest values read from the car. obdConnected is false while (re)connecting.
VehicleData latest();

}  // namespace obd
