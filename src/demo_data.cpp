#include "demo_data.h"

#include <math.h>

// A small driving simulation of a 1.5 L petrol car with a 5-speed manual gearbox.
// It loops through a city/highway drive: idle, pull away, shift up, cruise, slow down, stop.
// Every value comes from what the simulated engine is doing, so they move together like a
// real car (e.g. MAP and load drop and timing advance rises when you lift off the throttle).
namespace {

/************************************************************************************
 *            Car model
 ************************************************************************************/
constexpr float kIdleRpm = 800;
// Engine rpm per km/h in each gear (index 0 unused). Typical small-hatchback 5-speed.
constexpr float kRpmPerKmh[] = {0, 128, 75, 52, 40, 32};
// Acceleration in km/h per second at full throttle, per gear.
constexpr float kAccelAtFullThrottle[] = {0, 9.0f, 6.0f, 4.0f, 2.8f, 2.0f};
constexpr int kTopGear = 5;

/************************************************************************************
 *            Drive script (repeats forever)
 ************************************************************************************/
enum class Phase { Idle, Accelerate, Cruise, Brake };

struct Step {
    Phase phase;
    float targetKmh;   // Speed to reach (Accelerate/Brake) or hold (Cruise)
    float seconds;     // How long to stay (Idle/Cruise)
    float throttle;    // Pedal % while accelerating
    bool cruiseControl;  // Cruise: driver switches on cruise control after a couple of seconds
};

constexpr Step kScript[] = {
    {Phase::Idle, 0, 4, 0, false},          // Waiting at a traffic light
    {Phase::Accelerate, 50, 0, 45, false},  // Pull away through 1st-3rd
    {Phase::Cruise, 50, 10, 0, true},       // City: cruise control on
    {Phase::Accelerate, 85, 0, 65, false},  // Merge onto a faster road (switches cruise off)
    {Phase::Cruise, 85, 20, 0, true},       // Highway: cruise control on, until braking
    {Phase::Brake, 40, 0, 0, false},        // Brake for traffic (switches cruise off)
    {Phase::Cruise, 40, 4, 0, false},       // Following traffic, no cruise
    {Phase::Accelerate, 70, 0, 80, false},  // Overtake, revving higher
    {Phase::Cruise, 70, 16, 0, true},       // Cruise control on again
    {Phase::Brake, 0, 0, 0, false},         // Slow down and stop
};
constexpr int kScriptLength = sizeof(kScript) / sizeof(kScript[0]);

/************************************************************************************
 *            Simulation state
 ************************************************************************************/
struct State {
    int step = 0;
    float stepTime = 0;  // Seconds spent in the current step
    float speed = 0;     // km/h
    int gear = 1;
    float shiftTimer = 0;  // >0 while the clutch is in for a gear change
    float shiftRpm = 4500;
    float throttle = 0;
    float rpm = kIdleRpm;
    float coolant = 70;  // Starts part-warm, reaches ~90 C within about a minute
    float intakeAir = 36;
    float time = 0;
    bool cruiseOn = false;      // Simulated cruise control holding the throttle
    float cruiseThrottle = 0;   // Throttle % it holds
    uint32_t noiseSeed = 12345;
};

State s;

// Small repeatable random numbers in -1..1, for sensor jitter.
float noise() {
    s.noiseSeed = s.noiseSeed * 1664525u + 1013904223u;
    return (static_cast<int32_t>(s.noiseSeed >> 8) % 2001) / 1000.0f - 1.0f;
}

// Moves `value` toward `target` with time constant `tau` seconds.
float approach(float value, float target, float tau, float dt) { return value + (target - value) * (1 - expf(-dt / tau)); }

// Highest gear that keeps the engine above `minRpm` at the current speed.
int gearFor(float speed, float minRpm) {
    for (int g = kTopGear; g > 1; g--) {
        if (speed * kRpmPerKmh[g] >= minRpm) return g;
    }
    return 1;
}

void nextStep() {
    s.step = (s.step + 1) % kScriptLength;
    s.stepTime = 0;
    s.cruiseOn = false;  // Leaving a cruise step = braking or accelerating: cruise switches off
    s.shiftRpm = 4000 + 900 * (noise() + 1) / 2;  // Each pull shifts at a slightly different rpm
}

void simulate(float dt) {
    const Step &step = kScript[s.step];
    s.stepTime += dt;
    float throttleTarget = 0;

    switch (step.phase) {
        case Phase::Idle:
            s.speed = 0;
            s.gear = 1;
            if (s.stepTime >= step.seconds) nextStep();
            break;

        case Phase::Accelerate:
            if (s.shiftTimer > 0) {
                s.shiftTimer -= dt;  // Clutch in: off the throttle, speed holds
            } else {
                throttleTarget = step.throttle + 4 * noise();
                s.speed += kAccelAtFullThrottle[s.gear] * (s.throttle / 100) * dt;
                if (s.speed * kRpmPerKmh[s.gear] >= s.shiftRpm && s.gear < kTopGear) {
                    s.gear++;
                    s.shiftTimer = 0.5f;
                }
            }
            if (s.speed >= step.targetKmh) nextStep();
            break;

        case Phase::Cruise:
            s.gear = gearFor(s.speed, 1900);
            if (step.cruiseControl && !s.cruiseOn && s.stepTime >= 1) {
                s.cruiseOn = true;  // Driver sets cruise once the speed has settled
                s.cruiseThrottle = 8 + step.targetKmh * 0.16f;
            }
            if (s.cruiseOn) {
                // Cruise holds the throttle still; speed only drifts slightly (gentle slopes)
                s.speed = approach(s.speed, step.targetKmh + 0.4f * noise(), 3, dt);
                throttleTarget = s.cruiseThrottle;
            } else {
                s.speed = approach(s.speed, step.targetKmh + 1.5f * noise(), 2, dt);
                throttleTarget = 8 + s.speed * 0.16f + 2 * noise();  // Just enough to hold speed
            }
            if (s.stepTime >= step.seconds) nextStep();
            break;

        case Phase::Brake:
            s.speed = fmaxf(step.targetKmh, s.speed - 3.5f * dt);  // Engine braking + light brakes
            if (s.speed * kRpmPerKmh[s.gear] < 1500 && s.gear > 2) s.gear--;  // Downshift
            if (s.speed <= step.targetKmh + 0.1f) nextStep();
            break;
    }

    s.throttle = approach(s.throttle, fmaxf(0, throttleTarget), 0.25f, dt);

    // Engine speed follows the wheels through the gearbox, except when the clutch is in.
    const bool clutchIn = s.shiftTimer > 0 || s.speed < 12;
    float rpmTarget = s.speed * kRpmPerKmh[s.gear];
    if (clutchIn) {
        // Pulling away: clutch slipping at ~1500 rpm. Stopped or shifting: falls to idle.
        const bool launching = step.phase == Phase::Accelerate && s.shiftTimer <= 0;
        rpmTarget = launching ? fmaxf(rpmTarget, 1500 + 10 * s.throttle) : kIdleRpm;
    }
    rpmTarget = fmaxf(rpmTarget, kIdleRpm);
    s.rpm = approach(s.rpm, rpmTarget, clutchIn ? 0.35f : 0.1f, dt);

    // Coolant warms up toward the thermostat (~90 C) faster at higher rpm, then the fan
    // keeps it cycling a few degrees around that.
    const float coolantTarget = 90 + 2.5f * sinf(s.time / 45);
    s.coolant = approach(s.coolant, coolantTarget, s.coolant < 85 ? 30 * kIdleRpm / s.rpm : 20, dt);

    // Intake air heats up when stopped (engine-bay heat) and cools with airflow when moving.
    const float intakeTarget = s.speed < 5 ? 46 : 34 + s.throttle * 0.05f;
    s.intakeAir = approach(s.intakeAir, intakeTarget, 40, dt);

    s.time += dt;
}

}  // namespace

VehicleData makeDemoData(uint32_t nowMs) {
    static uint32_t lastMs = nowMs;
    float dt = (nowMs - lastMs) / 1000.0f;
    lastMs = nowMs;
    if (dt > 0.5f) dt = 0.5f;  // Don't jump far ahead after a pause
    if (dt > 0) simulate(dt);

    const bool engineBraking = s.throttle < 1 && s.rpm > 1300;
    const bool idling = s.speed < 1 && s.throttle < 1;

    VehicleData d;
    d.isDemo = true;
    d.obdConnected = false;  // Simulated values, no adapter involved
    d.rpm = static_cast<int32_t>(s.rpm + 15 * noise());
    d.throttle = s.throttle;
    d.speedKmh = s.speed;

    // Manifold pressure: vacuum (low kPa) at idle and engine braking, near atmospheric at full throttle.
    float map = 30 + s.throttle * 0.72f;
    if (idling) map = 33;
    if (engineBraking) map = 21;
    d.manifoldPressure = fminf(99, map + 1.0f * noise());

    // Long-term fuel trim: learned slowly, so it barely moves; a healthy engine sits near 0.
    d.fuelTrim = 2.5f + 1.5f * sinf(nowMs / 60000.0f) + 0.2f * noise();

    // Timing advance: more at light load and higher rpm, less when the engine works hard.
    float timing = 8 + fminf(s.rpm / 220, 22) - (d.manifoldPressure - 30) * 0.2f;
    if (idling) timing = 10;
    d.timingAdvance = fmaxf(0, fminf(38, timing + 0.8f * noise()));

    d.coolantTemp = s.coolant;
    d.intakeAirTemp = s.intakeAir;
    d.batteryVoltage = (idling ? 13.9f : 14.2f) + 0.04f * noise();  // Alternator charging
    return d;
}

cruise::Status makeDemoCruiseStatus() {
    cruise::Status status;
    status.engaged = s.cruiseOn;
    status.percent = static_cast<int>(lroundf(s.cruiseThrottle));
    return status;
}
