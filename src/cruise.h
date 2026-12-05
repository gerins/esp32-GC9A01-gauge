#pragma once

#include <stdint.h>

// Cruise control: a servo pulls the throttle, set with a rotary encoder.
//
//   Rotate encoder ....... move the throttle (2 degrees per click)
//   Press (under 4 s) .... cruise holding: remember the position and release to idle
//                          released: resume the remembered position (not while braking)
//   Hold 4 s ............. save the current position as the new idle (shown as "IDLE SAVED")
//   Brake ................ remember the position and release to idle (250 ms debounce)
//
// Runs in its own FreeRTOS task above the screen's priority, checking the inputs every 1 ms,
// so drawing never delays the brake. The servo goes to idle at power-on, and stays there while
// locked (update mode). The idle position is stored in flash ("servo"/"defpos", same as the
// standalone cruise control sketch, so an existing calibration carries over).
namespace cruise {

struct Status {
    bool engaged = false;        // Servo away from idle (cruise holding the throttle)
    int angle = 0;               // Current servo angle
    int idleAngle = 0;           // Saved idle angle
    int percent = 0;             // How far from idle toward the end of travel, 0-100
    bool idleJustSaved = false;  // True for a moment after a 4 s hold saved a new idle
};

// Call first thing in setup(): moves the servo to idle and starts the cruise task.
void begin();

// true = force the throttle to idle and ignore the encoder and button (e.g. in update mode).
void setLocked(bool locked);

Status status();

}  // namespace cruise
