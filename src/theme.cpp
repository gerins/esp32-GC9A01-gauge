#include "theme.h"

#include <Preferences.h>

namespace theme {

const Entry kEntries[] = {
    {"timing", "Timing advance (top arc)", &GaugeColors::timing},
    {"map", "MAP (bottom arc)", &GaugeColors::map},
    {"coolant", "Coolant temperature (left arc)", &GaugeColors::coolant},
    {"intakeAir", "Intake air temperature (right arc)", &GaugeColors::intakeAir},
    {"throttle", "Throttle (outer ring)", &GaugeColors::throttle},
    {"trim", "Fuel trim (middle ring)", &GaugeColors::fuelTrim},
    {"voltage", "Battery voltage (inner ring)", &GaugeColors::voltage},
};
const int kEntryCount = sizeof(kEntries) / sizeof(kEntries[0]);

namespace {
constexpr const char *kNamespace = "gauge-colors";
constexpr const char *kRotationKey = "rotation";
GaugeColors colors;
uint16_t rotationDegrees = kDefaultRotation;

bool isValidRotation(uint16_t degrees) { return degrees == 0 || degrees == 90 || degrees == 180 || degrees == 270; }
}  // namespace

void load() {
    Preferences prefs;
    const GaugeColors defaults;
    colors = defaults;
    rotationDegrees = kDefaultRotation;
    if (!prefs.begin(kNamespace, true)) return;  // Nothing saved yet: keep the defaults
    for (int i = 0; i < kEntryCount; i++) {
        const Entry &e = kEntries[i];
        colors.*e.field = prefs.getUInt(e.key, defaults.*e.field);
    }
    const uint16_t saved = prefs.getUShort(kRotationKey, kDefaultRotation);
    if (isValidRotation(saved)) rotationDegrees = saved;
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
}

}  // namespace theme
