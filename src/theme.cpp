#include "theme.h"

#include <Preferences.h>

namespace theme {

const Entry kEntries[] = {
    {"timing", "Timing advance (top arc)", &GaugeColors::timing},
    {"load", "Engine load (bottom arc)", &GaugeColors::load},
    {"coolant", "Coolant temperature (left arc)", &GaugeColors::coolant},
    {"intakeAir", "Intake air temperature (right arc)", &GaugeColors::intakeAir},
    {"map", "MAP (outer ring)", &GaugeColors::map},
    {"throttle", "Throttle (middle ring)", &GaugeColors::throttle},
    {"voltage", "Battery voltage (inner ring)", &GaugeColors::voltage},
};
const int kEntryCount = sizeof(kEntries) / sizeof(kEntries[0]);

namespace {
constexpr const char *kNamespace = "gauge-colors";
GaugeColors colors;
}  // namespace

void load() {
    Preferences prefs;
    const GaugeColors defaults;
    colors = defaults;
    if (!prefs.begin(kNamespace, true)) return;  // Nothing saved yet: keep the defaults
    for (int i = 0; i < kEntryCount; i++) {
        const Entry &e = kEntries[i];
        colors.*e.field = prefs.getUInt(e.key, defaults.*e.field);
    }
    prefs.end();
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
}

}  // namespace theme
