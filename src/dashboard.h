#pragma once

#include <lvgl.h>

#include "cruise.h"
#include "theme.h"
#include "vehicle_data.h"

// Watch-style engine dashboard for the 240x240 round screen.
//
//   Top edge arc ........ ignition timing advance
//   Bottom edge arc ..... manifold pressure (MAP, kPa); cruise throttle % (grey pill "CC 40%"; arc turns yellow) while cruise holds
//   Left edge arc ....... coolant temperature (red), white ticks mark the optimum range
//   Right edge arc ...... intake air temperature
//   Side columns ........ coolant (left) and intake air (right) values with a °C chip
//   Centre .............. big RPM (red past the redline); below it "RPM" (or the trouble code
//                         when the check engine light is on), the Bluetooth/WiFi icon (green = OBD adapter
//                         connected), then a "CRUISE" / "IDLE SAVED" pill when relevant
//   Concentric rings .... throttle (outer), long-term fuel trim (middle, centred on 0 at the top), battery voltage (inner), with values beside
namespace dashboard {

void create(lv_obj_t *screen);

// Redraws only the parts whose shown value changed.
void show(const VehicleData &data);

// true: the link icon shows the WiFi symbol (looking for the update WiFi at startup).
// false: it shows the OBD adapter's symbol (Bluetooth or WiFi, per config.h).
void showWifiSearch(bool searching);

// Cruise pill right of the link icon: yellow "CRUISE" while cruise holds the throttle,
// "IDLE SAVED" for a moment after saving a new idle position, hidden otherwise and while a
// trouble code is shown.
void showCruise(const cruise::Status &status);

// Recolours the arcs, rings, ENG/AIR captions and ring bullets (e.g. after changing them on the web page).
void applyColors(const GaugeColors &colors);

}  // namespace dashboard
