#pragma once

#include <stdint.h>

#include "vehicle_data.h"

// Fake but believable engine values that change over time, for testing the
// dashboard without a car. Replace with real OBD readings later.
VehicleData makeDemoData(uint32_t nowMs);
