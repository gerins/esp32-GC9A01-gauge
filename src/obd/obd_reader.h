#pragma once

#include <Arduino.h>

#include "../vehicle_data.h"

// Reads engine data from an ELM327 adapter (WiFi or Bluetooth, see config.h) in a background
// FreeRTOS task, so slow K-line replies never freeze the screen.
//
// Polling priority (K-line manages roughly 8-12 requests per second in total):
//   - RPM ............................ every other request (~5 per second)
//   - Throttle, MAP, speed ........... about 1 per second each
//   - Coolant, intake air, timing, fuel trim  about every 1-2 seconds each
//   - Battery voltage (ELM327 "ATRV") once per second; measured by the adapter, no K-line time
//   - Trouble codes .................. every 10 seconds
namespace obd {

void begin();

// Latest values read from the car. obdConnected = car answering; adapterConnected = linked to
// the ELM327 but the car is not answering (ignition off); obdConnecting = still looking for the adapter.
VehicleData latest();

// The Bluetooth adapter address remembered in flash by auto-detect ("" if none).
String rememberedAdapter();

// The car protocol saved after the last successful connection, e.g. "KWP2000 fast init" ("" if none).
const char *savedProtocolName();

// Clears the remembered address and car protocol. On the next start the address in config.h is tried first,
// then a scan if that fails.
void forgetAdapter();

}  // namespace obd
