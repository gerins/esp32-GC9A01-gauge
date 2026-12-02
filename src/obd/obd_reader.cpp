#include "obd_reader.h"

#include <Arduino.h>
#include <stdlib.h>
#include <string.h>

#include "../../config.h"
#include "elm327.h"

#if OBD_USE_BLUETOOTH
#include <BluetoothSerial.h>
#else
#include <WiFi.h>
#endif

namespace obd {
namespace {

/************************************************************************************
 *            Shared data (written by the OBD task, read by the UI loop)
 ************************************************************************************/
portMUX_TYPE dataLock = portMUX_INITIALIZER_UNLOCKED;
VehicleData shared;

template <typename Fn>
void update(Fn change) {
    taskENTER_CRITICAL(&dataLock);
    change(shared);
    taskEXIT_CRITICAL(&dataLock);
}

/************************************************************************************
 *            Transport: WiFi TCP or Bluetooth serial to the adapter
 ************************************************************************************/
#if OBD_USE_BLUETOOTH
BluetoothSerial link;

bool connectTransport() {
    static bool started = false;
    if (!started) {
        // Master mode (we connect to the adapter). disableBLE = true frees the RAM reserved for
        // Bluetooth Low Energy, which ELM327 Classic adapters don't use.
        link.begin("ESP32-Gauge", true, true);
        link.setPin(config::kObdBluetoothPin, strlen(config::kObdBluetoothPin));
        started = true;
    }
    if (link.connected()) return true;
    Serial.printf("OBD: connecting to Bluetooth \"%s\"...\n", config::kObdBluetoothName);
    return link.connect(config::kObdBluetoothName);  // Blocks for several seconds if not found
}

bool transportConnected() { return link.connected(); }
void disconnectTransport() { link.disconnect(); }

#else
NetworkClient link;

bool connectTransport() {
    if (WiFi.status() != WL_CONNECTED) {
        Serial.printf("OBD: joining adapter WiFi \"%s\"...\n", config::kObdWifiSsid);
        WiFi.mode(WIFI_STA);
        WiFi.begin(config::kObdWifiSsid, config::kObdWifiPassword);
        for (int i = 0; i < 100 && WiFi.status() != WL_CONNECTED; i++) vTaskDelay(pdMS_TO_TICKS(100));
        if (WiFi.status() != WL_CONNECTED) return false;
    }
    if (link.connected()) return true;
    Serial.printf("OBD: connecting to %s:%u...\n", config::kObdHost, config::kObdPort);
    if (!link.connect(config::kObdHost, config::kObdPort, 3000)) return false;
    link.setNoDelay(true);  // Send each short command immediately
    return true;
}

bool transportConnected() { return link.connected(); }
void disconnectTransport() { link.stop(); }
#endif

/************************************************************************************
 *            Polling
 ************************************************************************************/
Elm327 elm;
char reply[128];

constexpr uint8_t kRpm = 0x0C;
constexpr uint8_t kMediumPids[] = {0x11, 0x0B, 0x0D};        // Throttle, MAP, speed
constexpr uint8_t kLowPids[] = {0x05, 0x0F, 0x0E, 0x04};     // Coolant, intake air, timing, load
constexpr int kNoDataLimit = 3;   // Stop asking for a PID the car keeps refusing
constexpr int kFailureLimit = 3;  // Reconnect after this many timeouts in a row

uint8_t noDataCount[256];

bool isSupported(uint8_t pid) { return noDataCount[pid] < kNoDataLimit; }

// Converts a Mode 01 reply into the matching VehicleData field.
void store(uint8_t pid, const uint8_t *b) {
    update([&](VehicleData &d) {
        switch (pid) {
            case 0x0C: d.rpm = (b[0] * 256 + b[1]) / 4; break;
            case 0x11: d.throttle = b[0] * 100.0f / 255; break;
            case 0x0B: d.manifoldPressure = b[0]; break;
            case 0x0D: d.speedKmh = b[0]; break;
            case 0x05: d.coolantTemp = b[0] - 40.0f; break;
            case 0x0F: d.intakeAirTemp = b[0] - 40.0f; break;
            case 0x0E: d.timingAdvance = b[0] / 2.0f - 64; break;
            case 0x04: d.engineLoad = b[0] * 100.0f / 255; break;
        }
    });
}

// Returns false if the adapter stopped answering.
bool readPid(uint8_t pid) {
    const int dataBytes = (pid == kRpm) ? 2 : 1;
    char cmd[8];
    // Trailing "1" = "expect one reply": the ELM327 answers as soon as it arrives instead of
    // waiting out its timeout. Often doubles the request rate on K-line.
    snprintf(cmd, sizeof(cmd), config::kObdExpectSingleReply ? "01%02X1" : "01%02X", pid);
    if (!elm.command(cmd, reply, sizeof(reply), 1500)) return false;

    uint8_t data[2];
    if (elm::parseMode01(reply, pid, data, dataBytes) == dataBytes) {
        noDataCount[pid] = 0;
        store(pid, data);
    } else if (elm::isNoData(reply)) {
        noDataCount[pid]++;
    }
    return true;
}

bool readBatteryVoltage() {
    if (!elm.command("ATRV", reply, sizeof(reply), 500)) return false;
    const float volts = strtof(reply, nullptr);  // e.g. "13.8V"
    if (volts > 0) update([&](VehicleData &d) { d.batteryVoltage = volts; });
    return true;
}

bool readTroubleCodes() {
    if (!elm.command("0101", reply, sizeof(reply), 1500)) return false;
    uint8_t status[4];
    if (elm::parseMode01(reply, 0x01, status, 4) < 1) return true;

    const uint8_t count = status[0] & 0x7F;  // Bit 7 = check engine light, bits 0-6 = number of codes
    char code[6] = "";
    if (count > 0) {
        if (!elm.command("03", reply, sizeof(reply), 3000)) return false;
        elm::parseFirstTroubleCode(reply, code, sizeof(code));
    }
    update([&](VehicleData &d) {
        d.faultCount = count;
        strncpy(d.faultCode, code, sizeof(d.faultCode));
    });
    return true;
}

// Polls until the link fails.
void pollLoop() {
    uint32_t slot = 0, mediumIndex = 0, lowIndex = 0;
    uint32_t lastVoltageMs = 0, lastFaultsMs = 0;
    bool firstPass = true;
    int failures = 0;

    while (transportConnected() && failures < kFailureLimit) {
        const uint32_t now = millis();
        bool ok;

        if (firstPass || now - lastVoltageMs >= 1000) {
            lastVoltageMs = now;
            ok = readBatteryVoltage();
        } else if (now - lastFaultsMs >= 10000 || lastFaultsMs == 0) {
            lastFaultsMs = now;
            ok = readTroubleCodes();
        } else {
            // Every other request is RPM; the rest alternate between medium and low priority.
            uint8_t pid;
            if (slot % 2 == 0) {
                pid = kRpm;
            } else if ((slot / 2) % 2 == 0) {
                pid = kMediumPids[mediumIndex++ % sizeof(kMediumPids)];
            } else {
                pid = kLowPids[lowIndex++ % sizeof(kLowPids)];
            }
            slot++;
            if (!isSupported(pid)) continue;
            ok = readPid(pid);
        }

        firstPass = false;
        failures = ok ? 0 : failures + 1;
    }
}

void obdTask(void *) {
    for (;;) {
        // Clear old readings so the gauges drop to zero instead of freezing on stale values.
        update([](VehicleData &d) { d = VehicleData{}; });

        if (!connectTransport()) {
            vTaskDelay(pdMS_TO_TICKS(3000));
            continue;
        }

        elm.attach(link);
        Serial.println("OBD: initialising ELM327 (K-line bus init can take a few seconds)...");
        if (!elm.initialize()) {
            Serial.println("OBD: no reply from the car; is the ignition on?");
            disconnectTransport();
            vTaskDelay(pdMS_TO_TICKS(3000));
            continue;
        }

        Serial.println("OBD: connected");
        memset(noDataCount, 0, sizeof(noDataCount));
        update([](VehicleData &d) { d.obdConnected = true; });

        pollLoop();

        Serial.println("OBD: link lost, reconnecting");
        disconnectTransport();
    }
}

}  // namespace

void begin() {
    // Core 0, next to the WiFi/Bluetooth stack; the UI loop runs on core 1.
    xTaskCreatePinnedToCore(obdTask, "obd", 6144, nullptr, 1, nullptr, 0);
}

VehicleData latest() {
    taskENTER_CRITICAL(&dataLock);
    VehicleData copy = shared;
    taskEXIT_CRITICAL(&dataLock);
    copy.obdConnecting = !copy.obdConnected;  // The task never gives up, so "not connected" = "retrying"
    return copy;
}

}  // namespace obd
