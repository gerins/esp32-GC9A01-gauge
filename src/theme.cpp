#include "theme.h"

#include <Preferences.h>

#include "../config.h"

namespace theme {

const Entry kEntries[] = {
    {"timing", "Timing advance (top arc)", &GaugeColors::timing},
    {"map", "MAP (bottom arc)", &GaugeColors::map},
    {"coolant", "Coolant temperature (left arc)", &GaugeColors::coolant},
    {"intakeAir", "Intake air temperature (right arc)", &GaugeColors::intakeAir},
    {"throttle", "Throttle (outer ring)", &GaugeColors::throttle},
    {"voltage", "Battery voltage (middle ring)", &GaugeColors::voltage},
    {"trim", "Fuel trim (inner ring)", &GaugeColors::fuelTrim},
};
const int kEntryCount = sizeof(kEntries) / sizeof(kEntries[0]);

namespace {
constexpr const char *kNamespace = "gauge-colors";
constexpr const char *kRotationKey = "rotation";
GaugeColors colors;
uint16_t rotationDegrees = kDefaultRotation;

constexpr const char *kDemoKey = "demo";
constexpr DemoMode kDefaultDemoMode = config::kDemoMode ? DemoMode::Always
                                      : config::kDemoFallbackMs > 0 ? DemoMode::WhenDisconnected
                                                                    : DemoMode::Off;
DemoMode demo = kDefaultDemoMode;

bool isValidRotation(uint16_t degrees) { return degrees == 0 || degrees == 90 || degrees == 180 || degrees == 270; }
}  // namespace

DemoMode demoMode() { return demo; }

void saveDemoMode(DemoMode mode) {
    if (static_cast<uint8_t>(mode) > static_cast<uint8_t>(DemoMode::Always)) return;
    demo = mode;
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return;
    prefs.putUChar(kDemoKey, static_cast<uint8_t>(mode));
    prefs.end();
}

void load() {
    Preferences prefs;
    const GaugeColors defaults;
    colors = defaults;
    rotationDegrees = kDefaultRotation;
    demo = kDefaultDemoMode;
    if (!prefs.begin(kNamespace, true)) return;  // Nothing saved yet: keep the defaults
    for (int i = 0; i < kEntryCount; i++) {
        const Entry &e = kEntries[i];
        colors.*e.field = prefs.getUInt(e.key, defaults.*e.field);
    }
    const uint16_t saved = prefs.getUShort(kRotationKey, kDefaultRotation);
    if (isValidRotation(saved)) rotationDegrees = saved;
    const uint8_t savedDemo = prefs.getUChar(kDemoKey, static_cast<uint8_t>(kDefaultDemoMode));
    if (savedDemo <= static_cast<uint8_t>(DemoMode::Always)) demo = static_cast<DemoMode>(savedDemo);
    prefs.end();
}

uint16_t rotation() { return rotationDegrees; }

void saveRotation(uint16_t degrees) {
    if (!isValidRotation(degrees)) return;
    rotationDegrees = degrees;
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return;
    prefs.putUShort(kRotationKey, degrees);
    prefs.end();
}

lv_display_rotation_t lvglRotation() {
    switch (rotationDegrees) {
        case 90: return LV_DISPLAY_ROTATION_90;
        case 180: return LV_DISPLAY_ROTATION_180;
        case 270: return LV_DISPLAY_ROTATION_270;
        default: return LV_DISPLAY_ROTATION_0;
    }
}

const GaugeColors &current() { return colors; }

void save(const GaugeColors &newColors) {
    colors = newColors;
    Preferences prefs;
    if (!prefs.begin(kNamespace, false)) return;
    for (int i = 0; i < kEntryCount; i++) prefs.putUInt(kEntries[i].key, colors.*kEntries[i].field);
    prefs.end();
}

void resetToDefaults() {
    Preferences prefs;
    if (prefs.begin(kNamespace, false)) {
        prefs.clear();
        prefs.end();
    }
    colors = GaugeColors{};
    rotationDegrees = kDefaultRotation;
    demo = kDefaultDemoMode;
}

}  // namespace theme
