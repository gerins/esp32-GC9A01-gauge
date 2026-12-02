#include "demo_data.h"

#include <math.h>
#include <string.h>

VehicleData makeDemoData(uint32_t nowMs) {
    const float t = nowMs / 1000.0f;  // seconds since boot

    // Throttle: repeated "accelerate, ease off" cycles, 0..1
    const float pedal = 0.5f - 0.5f * cosf(t * 0.6f);
    const float pedalSquared = pedal * pedal;

    VehicleData d;
    d.obdConnected = true;
    d.throttle = 5 + 85 * pedalSquared;
    d.rpm = static_cast<int32_t>(800 + 6000 * pedalSquared);  // Peaks past a 6500 redline
    d.engineLoad = 18 + 75 * pedal;
    d.manifoldPressure = 30 + 68 * pedal;
    d.timingAdvance = 10 + 22 * sinf(pedal * 3.14159f);  // Most advance at mid revs

    // Coolant warms up over the first minute, then hovers around 90 C
    d.coolantTemp = 90 - 50 * expf(-t / 20.0f) + 2 * sinf(t * 0.1f);
    d.intakeAirTemp = 34 + 6 * sinf(t * 0.05f);
    d.batteryVoltage = 14.1f + 0.2f * sinf(t * 0.7f);

    // Every 30 s: OBD link drops for 3 s, then a check-engine code shows for 5 s
    const uint32_t phase = static_cast<uint32_t>(t) % 30;
    d.obdConnected = !(phase >= 20 && phase < 23);
    if (phase >= 25) {
        d.faultCount = 2;
        strcpy(d.faultCode, "P0301");  // Cylinder 1 misfire
    }
    return d;
}
