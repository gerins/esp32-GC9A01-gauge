#include "network_time.h"

#include <Arduino.h>
#include <WiFi.h>

namespace network_time {

namespace {
bool wasConnected = false;
}  // namespace

void begin(const char *ssid, const char *password, const char *timeZone, const char *ntpServer) {
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(ssid, password);
    Serial.printf("Connecting to WiFi \"%s\"...\n", ssid);

    // Must come after WiFi.begin(): SNTP needs the network stack initialised.
    // It keeps retrying in the background until WiFi is up.
    configTzTime(timeZone, ntpServer);
}

void update() {
    const bool connected = WiFi.isConnected();
    if (connected == wasConnected) return;

    wasConnected = connected;
    if (connected) {
        Serial.printf("WiFi connected, IP %s\n", WiFi.localIP().toString().c_str());
    } else {
        Serial.println("WiFi disconnected, reconnecting...");
    }
}

bool isConnected() { return wasConnected; }

bool now(struct tm &out) {
    // Timeout 0 = return immediately instead of waiting for a sync.
    return getLocalTime(&out, 0);
}

}  // namespace network_time
