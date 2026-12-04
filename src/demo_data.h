#pragma once

#include <stdint.h>

#include "cruise.h"
#include "vehicle_data.h"

// Fake but believable engine values that change over time, for testing the
// dashboard without a car. Replace with real OBD readings later.
VehicleData makeDemoData(uint32_t nowMs);

// The demo's simulated cruise control, for the gauge's CRUISE indicator only.
// It never touches the real servo. Call after makeDemoData() for the same frame.
cruise::Status makeDemoCruiseStatus();
