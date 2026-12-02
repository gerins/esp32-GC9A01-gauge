#pragma once

#include <math.h>
#include <stdint.h>

#include "../config.h"
#include "vehicle_data.h"

// Moves a displayed value smoothly toward its latest reading, like a gauge needle.
// timeConstantMs is how long it takes to cover ~63% of a jump.
class Smoother {
   public:
    float update(float target, float elapsedMs, float timeConstantMs) {
        if (!primed_) {
            value_ = target;
            primed_ = true;
        } else {
            value_ += (target - value_) * (1.0f - expf(-elapsedMs / timeConstantMs));
        }
        return value_;
    }

   private:
    float value_ = 0;
    bool primed_ = false;
};

// Smooths every numeric field of the readings; status fields are passed through unchanged.
class VehicleDataSmoother {
   public:
    VehicleData update(const VehicleData &target, float elapsedMs) {
        const float fast = config::kRpmSmoothingMs;
        const float slow = config::kOtherSmoothingMs;

        VehicleData shown = target;
        shown.rpm = lroundf(rpm_.update(target.rpm, elapsedMs, fast));
        shown.throttle = throttle_.update(target.throttle, elapsedMs, fast);
        shown.manifoldPressure = map_.update(target.manifoldPressure, elapsedMs, fast);
        shown.engineLoad = load_.update(target.engineLoad, elapsedMs, slow);
        shown.timingAdvance = timing_.update(target.timingAdvance, elapsedMs, slow);
        shown.coolantTemp = coolant_.update(target.coolantTemp, elapsedMs, slow);
        shown.intakeAirTemp = intakeAir_.update(target.intakeAirTemp, elapsedMs, slow);
        shown.batteryVoltage = voltage_.update(target.batteryVoltage, elapsedMs, slow);
        shown.speedKmh = speed_.update(target.speedKmh, elapsedMs, slow);
        shown.fuelRateLph = fuel_.update(target.fuelRateLph, elapsedMs, kFuelSmoothingMs);
        return shown;
    }

   private:
    // Fuel use jumps around with every throttle movement (and drops to 0 when coasting),
    // so it's smoothed more heavily than the other values to stay readable.
    static constexpr float kFuelSmoothingMs = 1500;
    Smoother rpm_, throttle_, map_, load_, timing_, coolant_, intakeAir_, voltage_, speed_, fuel_;
};
