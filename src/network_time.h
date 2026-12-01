#pragma once

#include <time.h>

// Connects to WiFi and keeps the ESP32 clock synced over SNTP, without blocking.
// WiFi reconnects automatically, and SNTP re-syncs in the background (every hour by default).
namespace network_time {

void begin(const char *ssid, const char *password, const char *timeZone, const char *ntpServer);

// Call every loop. Logs WiFi connect/disconnect to Serial.
void update();

bool isConnected();

// Fills `out` with local time and returns true once the clock has been synced at least once.
bool now(struct tm &out);

}  // namespace network_time
