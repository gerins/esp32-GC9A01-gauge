#include "cruise.h"

#include <Arduino.h>
#include <ESP32Servo.h>
#include <Preferences.h>
#include <esp_task_wdt.h>

#include "../config.h"

namespace cruise {
namespace {

Servo throttleServo;

// Owned by the cruise task (the only writer of the servo).
int angle = config::kServoIdleDefault;
int idleAngle = config::kServoIdleDefault;
int lastCruiseAngle = config::kServoIdleDefault;  // Remembered on release/brake, used by resume
uint32_t idleSavedAtMs = 0;

volatile bool lockRequested = false;

portMUX_TYPE statusLock = portMUX_INITIALIZER_UNLOCKED;
Status shared;

/************************************************************************************
 *            Idle position in flash (same keys as the standalone cruise control sketch)
 ************************************************************************************/
void loadIdle() {
    Preferences prefs;
    if (!prefs.begin("servo", true)) return;
    const bool valid = prefs.getBool("valid", false);
    const int saved = prefs.getInt("defpos", -1);
    prefs.end();
    if (valid && saved >= config::kServoMin && saved <= config::kServoMax) {
        idleAngle = saved;
        Serial.printf("Cruise: idle position %d deg (saved)\n", saved);
    } else {
        Serial.printf("Cruise: idle position %d deg (default)\n", idleAngle);
    }
}

void saveIdle(int newIdle) {
    Preferences prefs;
    if (!prefs.begin("servo", false)) return;
    prefs.putInt("defpos", newIdle);
    prefs.putBool("valid", true);
    prefs.end();
    Serial.printf("Cruise: saved idle position %d deg\n", newIdle);
}

/************************************************************************************
 *            Servo
 ************************************************************************************/
void moveTo(int target) {
    if (target < config::kServoMin) target = config::kServoMin;
    if (target > config::kServoMax) target = config::kServoMax;
    if (target == angle) return;
    angle = target;
    throttleServo.write(angle);
}

void releaseToIdle() { moveTo(idleAngle); }

void publish(uint32_t now) {
    Status s;
    s.angle = angle;
    s.idleAngle = idleAngle;
    s.engaged = angle != idleAngle;
    const int span = angle > idleAngle ? config::kServoMax - idleAngle : idleAngle - config::kServoMin;
    s.percent = span > 0 ? abs(angle - idleAngle) * 100 / span : 0;
    s.idleJustSaved = idleSavedAtMs != 0 && now - idleSavedAtMs < config::kIdleSavedNoticeMs;
    taskENTER_CRITICAL(&statusLock);
    shared = s;
    taskEXIT_CRITICAL(&statusLock);
}

/************************************************************************************
 *            Inputs, checked every 1 ms by the cruise task
 ************************************************************************************/
// Brake: LOW for kBrakeDebounceMs = pressed. Remembers the position and releases to idle.
// Returns true while the brake is held, so the encoder can't open the throttle meanwhile.
bool handleBrake(uint32_t now) {
    static uint32_t pressedSince = 0;
    static bool triggered = false;
    static uint32_t lastTriggerMs = 0;

    if (digitalRead(config::kPinBrake) == HIGH) {
        pressedSince = 0;
        triggered = false;
        return false;
    }
    if (pressedSince == 0) pressedSince = now;
    if (!triggered && now - pressedSince >= config::kBrakeDebounceMs) {
        triggered = true;
        if (now - lastTriggerMs > config::kBrakeCooldownMs) {
            lastTriggerMs = now;
            if (angle != idleAngle) {
                lastCruiseAngle = angle;
                Serial.printf("Cruise: brake, released (remembered %d deg)\n", lastCruiseAngle);
            }
            releaseToIdle();
        }
    }
    return true;
}

// Encoder: on each rising edge of CLK, DT tells the direction.
void handleEncoder(bool brakeHeld) {
    static int previousClk = digitalRead(config::kPinEncoderClk);
    const int clk = digitalRead(config::kPinEncoderClk);
    if (clk != previousClk && clk == HIGH) {
        const int direction = digitalRead(config::kPinEncoderDt) != clk ? -1 : 1;
        const int target = angle + direction * config::kServoStepDegrees;
        // While braking, only allow moves back toward idle.
        const bool towardIdle = abs(target - idleAngle) < abs(angle - idleAngle);
        if (!brakeHeld || towardIdle) moveTo(target);
    }
    previousClk = clk;
}

// Button: press under 4 s = release / resume; hold 4 s = save current position as idle.
// Resume is refused while the brake pedal is held, so the throttle never opens against the brake.
void handleButton(uint32_t now, bool brakeHeld) {
    static bool down = false;
    static uint32_t downSince = 0;
    static bool holdDone = false;  // The 4 s action already ran for this press

    const bool pressed = digitalRead(config::kPinEncoderButton) == LOW;
    if (pressed && !down) {
        down = true;
        downSince = now;
        holdDone = false;
    } else if (pressed && down) {
        if (!holdDone && now - downSince >= config::kSaveIdleHoldMs) {
            holdDone = true;  // Save as soon as 4 s is reached, so the "IDLE SAVED" notice shows while held
            idleAngle = angle;
            lastCruiseAngle = angle;
            saveIdle(idleAngle);
            idleSavedAtMs = now;
        }
    } else if (!pressed && down) {
        down = false;
        const uint32_t held = now - downSince;
        if (holdDone || held < config::kShortPressMinMs) return;

        if (angle != idleAngle) {
            lastCruiseAngle = angle;  // Cruise holding: remember and release
            Serial.printf("Cruise: released (remembered %d deg)\n", lastCruiseAngle);
            releaseToIdle();
        } else if (brakeHeld) {
            Serial.println("Cruise: resume ignored, brake pressed");
        } else if (lastCruiseAngle != idleAngle) {
            Serial.printf("Cruise: resume %d deg\n", lastCruiseAngle);  // Released: resume
            moveTo(lastCruiseAngle);
        }
    }
}

void cruiseTask(void *) {
    esp_task_wdt_add(nullptr);  // A frozen cruise task reboots the ESP32 (servo then goes to idle)
    for (;;) {
        const uint32_t now = millis();
        const bool brakeHeld = handleBrake(now);  // Always checked first, even when locked
        if (lockRequested) {
            releaseToIdle();
        } else {
            handleEncoder(brakeHeld);
            handleButton(now, brakeHeld);
        }
        publish(now);
        esp_task_wdt_reset();
        vTaskDelay(1);  // ~1 ms
    }
}

}  // namespace

void begin() {
    if (!config::kCruiseEnabled) return;

    loadIdle();
    angle = idleAngle;
    lastCruiseAngle = idleAngle;

    pinMode(config::kPinEncoderClk, INPUT);
    pinMode(config::kPinEncoderDt, INPUT);
    pinMode(config::kPinEncoderButton, INPUT_PULLUP);
    pinMode(config::kPinBrake, INPUT);

    ESP32PWM::allocateTimer(0);
    throttleServo.setPeriodHertz(50);  // Standard analog servo
    throttleServo.attach(config::kPinServo, config::kServoPulseMinUs, config::kServoPulseMaxUs);
    throttleServo.write(angle);  // Idle straight away at power-on
    publish(millis());

    // Priority 3: above the screen/main loop (1) and the OBD task (1), so it always runs on time.
    xTaskCreatePinnedToCore(cruiseTask, "cruise", 4096, nullptr, 3, nullptr, 1);
}

void setLocked(bool locked) { lockRequested = locked; }

Status status() {
    taskENTER_CRITICAL(&statusLock);
    const Status s = shared;
    taskEXIT_CRITICAL(&statusLock);
    return s;
}

}  // namespace cruise
