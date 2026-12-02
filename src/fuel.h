#pragma once

#include "../config.h"
#include "vehicle_data.h"

// Estimated fuel use in litres per hour, from values the car already reports.
//
// "Speed-density": the air the engine breathes per second follows from the manifold pressure,
// the air temperature, the engine size and the RPM. Petrol burns with ~14.7 g of air per gram
// of fuel, so the fuel flow follows from the air flow.
inline float estimateFuelRateLph(const VehicleData &d) {
    // Coasting with the throttle shut above ~1300 rpm: the ECU cuts fuel completely.
    if (d.throttle < 1 && d.rpm > 1300) return 0;

    const float airKelvin = d.intakeAirTemp + 273.15f;
    const float airDensity = d.manifoldPressure / (0.287f * airKelvin);  // kg/m3 (kPa / (kJ/kg.K * K))
    const float intakeStrokesPerSecond = d.rpm / 120.0f;                 // 4-stroke: one intake per 2 revolutions
    const float airGramsPerSecond =
        airDensity * config::kEngineDisplacementL * intakeStrokesPerSecond * config::kVolumetricEfficiency;  // L * kg/m3 = g

    const float fuelGramsPerSecond = airGramsPerSecond / config::kAirFuelRatio;
    return fuelGramsPerSecond * 3600 / config::kFuelDensityGramsPerL;
}
