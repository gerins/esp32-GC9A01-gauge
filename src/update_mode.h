#pragma once

// Firmware update over WiFi from a web page.
//
// On every start the gauge tries to join the configured WiFi (home WiFi or a phone hotspot)
// for config::kUpdateWifiTimeoutMs:
//   - Connected:     "update mode". The screen shows the address to open in a browser; the page
//                    lets you upload a .bin from Arduino IDE (Sketch > Export Compiled Binary).
//                    Bluetooth is not started (there isn't enough RAM for WiFi and Bluetooth together).
//   - Not connected: WiFi is switched off completely, freeing its RAM, and the gauge starts
//                    normally (Bluetooth + OBD).
//
// Requires a partition scheme with OTA, e.g. "Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)".
namespace update_mode {

void begin(const char *ssid, const char *password);

// Call every loop. Runs the web server while in update mode.
void loop();

bool isChecking();  // Still trying to join the WiFi
bool isActive();    // In update mode: the dashboard is replaced by the update screen
bool isDone();      // Gave up on WiFi, which is now off: safe to start Bluetooth

}  // namespace update_mode
