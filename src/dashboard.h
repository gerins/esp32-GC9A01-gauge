#pragma once

#include <lvgl.h>
#include <stdint.h>
#include <time.h>

// Watch-style dashboard for the 240x240 round screen.
//
//   Top edge arc ........ RPM as % of max
//   Left edge arc ....... engine temperature (blue = cold, orange = hot)
//   Right edge arc ...... battery voltage
//   Bottom edge arc ..... ride time since power-on
//   Centre .............. date, WiFi pill, big HH / MM clock
//   Concentric rings .... RPM (outer), temperature, voltage (inner), with values below
//
// All setters only redraw when the shown value actually changes.
namespace dashboard {

void create(lv_obj_t *screen);

void setRpm(int32_t rpm);
void setEngineTemp(float celsius);
void setBatteryVoltage(float volts);
void setWifiConnected(bool connected);
void setTime(const struct tm &now);  // Updates clock and date
void setRideTime(uint32_t seconds);

}  // namespace dashboard
