#pragma once

#include <lvgl.h>
#include <stdint.h>

// Gauge colours and screen rotation that can be changed from the update web page.
// Saved in the ESP32's flash (NVS), so they survive power-off and firmware updates.
struct GaugeColors {
    uint32_t timing = 0x8B5CF6;     // Top arc: timing advance
    uint32_t fuelTrim = 0x22C55E;   // Inner ring + bullet: long-term fuel trim
    uint32_t coolant = 0xEF4444;    // Left arc + ENG caption: coolant temperature
    uint32_t intakeAir = 0x06B6D4;  // Right arc + AIR caption: intake air temperature
    uint32_t map = 0xF97316;        // Bottom arc: MAP
    uint32_t throttle = 0xFACC15;   // Outer ring + bullet: throttle
    uint32_t voltage = 0x3B82F6;    // Middle ring + bullet: battery voltage
};

namespace theme {

// One editable colour, for building the settings page.
struct Entry {
    const char *key;    // Name in flash and in the web form
    const char *label;  // Shown on the web page
    uint32_t GaugeColors::*field;
};
extern const Entry kEntries[];
extern const int kEntryCount;

void load();                           // Read saved colours and rotation from flash (defaults where none saved)
const GaugeColors &current();
void save(const GaugeColors &colors);  // Store in flash and make current
void resetToDefaults();                // Colours and rotation back to defaults

// Screen rotation in degrees: 0, 90, 180 or 270. 180 = how the gauge has been mounted so far.
constexpr uint16_t kDefaultRotation = 180;
uint16_t rotation();
void saveRotation(uint16_t degrees);  // Ignores anything other than 0/90/180/270
lv_display_rotation_t lvglRotation();  // The saved rotation as LVGL's value

// Demo values: never, while the car isn't connected (after config::kDemoFallbackMs), or always
// (no OBD at all). The default comes from config.h; the web page can change it.
enum class DemoMode : uint8_t { Off = 0, WhenDisconnected = 1, Always = 2 };
DemoMode demoMode();
void saveDemoMode(DemoMode mode);

}  // namespace theme
