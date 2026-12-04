#pragma once

// Copy this file to "secrets.h" and fill in your details.
// secrets.h is listed in .gitignore so your passwords are never committed.

// WiFi used for firmware updates (home WiFi or a phone hotspot, 2.4 GHz only): on every start
// the gauge tries this network for a few seconds; if it connects, it opens the update page
// instead of starting Bluetooth.
#define WIFI_SSID "your-wifi-name"
#define WIFI_PASSWORD "your-wifi-password"
