#pragma once

#include <stdint.h>

// One snapshot of the values shown on the dashboard.
// Each field maps to a standard OBD2 Mode 01 PID.
struct VehicleData {
    bool isDemo = false;        // Values are simulated, not from the car
    bool obdConnected = false;  // Car is answering OBD requests
    bool adapterConnected = false;  // Linked to the ELM327 adapter, but the car isn't answering (yet)
    bool obdConnecting = false; // No link to the adapter yet, still trying
    int32_t rpm = 0;            // PID 0x0C, engine speed (rpm)
    float fuelTrim = 0;         // PID 0x07, long-term fuel trim bank 1 (%; + = ECU adding fuel, - = removing)
    float timingAdvance = 0;    // PID 0x0E, ignition timing advance (degrees before TDC)
    float coolantTemp = 0;      // PID 0x05, engine coolant temperature (C)
    float intakeAirTemp = 0;    // PID 0x0F, intake air temperature (C)
    float batteryVoltage = 0;   // PID 0x42, control module voltage (V)
    float manifoldPressure = 0; // PID 0x0B, intake manifold absolute pressure (kPa)
    float throttle = 0;         // PID 0x11, throttle position (%)
    float speedKmh = 0;         // PID 0x0D, vehicle speed (km/h)
    float fuelRateLph = 0;      // Estimated fuel use (L/h), calculated from MAP, intake air and RPM
    uint8_t faultCount = 0;     // PID 0x01, number of stored trouble codes (check engine light)
    char faultCode[6] = "";     // Mode 03, first stored trouble code, e.g. "P0301"
};
