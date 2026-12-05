#include "obd_reader.h"

#include <Arduino.h>
#include <stdlib.h>
#include <string.h>

#include "../../config.h"
#include "elm327.h"

#if OBD_USE_BLUETOOTH
#include <BluetoothSerial.h>
#include <Preferences.h>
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

// Address being tried. Starts as the remembered address (flash), else the one in config.h.
String targetAddress;
int addressFailures = 0;
constexpr int kFailuresBeforeScan = 3;

String rememberedAddress() {
    Preferences prefs;
    if (!prefs.begin("obd", true)) return String();
    const String saved = prefs.getString("addr", "");
    prefs.end();
    return saved;
}

// Called once the ELM327 has answered its setup: this address is a working adapter.
void rememberAdapter() {
    if (targetAddress.length() == 0 || targetAddress.equalsIgnoreCase(rememberedAddress())) return;
    Preferences prefs;
    if (!prefs.begin("obd", false)) return;
    prefs.putString("addr", targetAddress);
    prefs.end();
    Serial.printf("OBD: remembered adapter %s for next time\n", targetAddress.c_str());
}

// Scans for nearby Bluetooth devices and picks the most likely OBD adapter: one named like the
// configured name, else one whose address starts with the ELM327 chip maker code.
String scanForAdapter() {
    Serial.printf("OBD: scanning for adapters (%u s)...\n", static_cast<unsigned>(config::kObdScanMs / 1000));
    BTScanResults *results = link.discover(config::kObdScanMs);
    if (results == nullptr) return String();

    String byName, byPrefix;
    const String prefix = String(config::kObdAddressPrefix);
    for (int i = 0; i < results->getCount(); i++) {
        BTAdvertisedDevice *device = results->getDevice(i);
        const String address = device->getAddress().toString(true);
        const String name = device->haveName() ? String(device->getName().c_str()) : String("(no name)");
        Serial.printf("OBD:   found %s %s\n", address.c_str(), name.c_str());
        if (byName.length() == 0 && device->haveName() && name.equalsIgnoreCase(config::kObdBluetoothName)) byName = address;
        if (byPrefix.length() == 0 && prefix.length() > 0 && address.startsWith(prefix)) byPrefix = address;
    }
    link.discoverClear();
    return byName.length() > 0 ? byName : byPrefix;
}

bool connectTo(const String &address) {
    // Many ELM327 clones hang up straight away when asked for an encrypted, authenticated
    // link and only accept a plain one (see kObdBluetoothSecure in config.h).
    const bool secure = config::kObdBluetoothSecure;
    const esp_spp_sec_t security = secure ? (ESP_SPP_SEC_ENCRYPT | ESP_SPP_SEC_AUTHENTICATE) : ESP_SPP_SEC_NONE;
    Serial.printf("OBD: connecting to Bluetooth %s (%s)...\n", address.c_str(), secure ? "secure" : "no security");
    const bool ok = link.connect(BTAddress(address), 0, security);  // Up to ~10 s if the adapter is off
    if (ok) Serial.printf("OBD: Bluetooth connected\n");
    return ok;
}

bool connectTransport() {
    static bool started = false;
    if (!started) {
        // Master mode (we connect to the adapter). disableBLE = true frees the RAM reserved for
        // Bluetooth Low Energy, which ELM327 Classic adapters don't use.
        link.begin("ESP32-Gauge", true, true);
        link.setPin(config::kObdBluetoothPin, strlen(config::kObdBluetoothPin));
        started = true;
        targetAddress = rememberedAddress();
        if (targetAddress.length() == 0) targetAddress = config::kObdBluetoothAddress;
    }
    if (link.connected()) return true;

    // By address: no scan needed, and works with adapters that don't send their name.
    if (targetAddress.length() > 0) {
        if (connectTo(targetAddress)) {
            addressFailures = 0;
            return true;
        }
        if (!config::kObdAutoDetect || ++addressFailures < kFailuresBeforeScan) return false;
    } else if (!config::kObdAutoDetect) {
        return false;
    }

    // Address unknown or keeps failing: look for an adapter nearby.
    addressFailures = 0;
    const String found = scanForAdapter();
    if (found.length() == 0) {
        Serial.println("OBD: no adapter found in the scan; is it powered?");
        return false;
    }
    targetAddress = found;  // Remembered in flash once the ELM327 answers (rememberAdapter)
    return connectTo(targetAddress);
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
void rememberAdapter() {}  // WiFi adapters are found by their fixed network name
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

// Adapter connected: keep the link open and ask the car until it answers, then read it.
// Returns when the adapter itself stops answering or the link drops.
void serveAdapter() {
    bool loggedWaiting = false;
    while (transportConnected()) {
        if (!loggedWaiting) Serial.println("OBD: asking the car (K-line start-up can take a few seconds)...");
        switch (elm.detectCar()) {
            case Elm327::CarStatus::AdapterSilent:
                Serial.println("OBD: adapter stopped answering");
                return;

            case Elm327::CarStatus::NotAnswering:
                if (!loggedWaiting) Serial.println("OBD: adapter connected, car not answering yet (ignition on?)");
                loggedWaiting = true;
                // The adapter's own voltage reading works without a car, so show it meanwhile.
                if (!readBatteryVoltage()) return;
                vTaskDelay(pdMS_TO_TICKS(2000));
                break;

            case Elm327::CarStatus::Answering:
                Serial.println("OBD: car connected, reading data");
                memset(noDataCount, 0, sizeof(noDataCount));
                update([](VehicleData &d) { d.obdConnected = true; });
                pollLoop();  // Until requests keep failing (ignition off, link lost)
                Serial.println("OBD: car stopped answering");
                update([](VehicleData &d) {
                    const VehicleData cleared;  // Drop stale engine values, keep "adapter connected"
                    d = cleared;
                    d.adapterConnected = true;
                });
                loggedWaiting = false;
                // After a failure the ELM327 may be stuck mid-request: reset it before asking again.
                if (!elm.setup()) return;
                break;
        }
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
        Serial.println("OBD: setting up ELM327...");
        if (!elm.setup()) {
            Serial.println("OBD: adapter not answering");
            disconnectTransport();
            vTaskDelay(pdMS_TO_TICKS(3000));
            continue;
        }
        update([](VehicleData &d) { d.adapterConnected = true; });
        rememberAdapter();  // It answered like an ELM327: try this address first from now on

        serveAdapter();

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
    // The task never gives up, so "no adapter link" = "retrying"
    copy.obdConnecting = !copy.obdConnected && !copy.adapterConnected;
    return copy;
}

#if OBD_USE_BLUETOOTH
String rememberedAdapter() { return rememberedAddress(); }

void forgetAdapter() {
    Preferences prefs;
    if (prefs.begin("obd", false)) {
        prefs.remove("addr");
        prefs.end();
    }
    targetAddress = config::kObdBluetoothAddress;  // In case the task is running this session
    Serial.println("OBD: remembered adapter forgotten");
}
#else
String rememberedAdapter() { return String(); }
void forgetAdapter() {}
#endif

}  // namespace obd
