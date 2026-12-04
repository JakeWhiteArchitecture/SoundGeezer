// Power: the on/off latch, the battery and deep sleep.  See docs/HARDWARE.md.
#pragma once

#include <Arduino.h>

namespace power {

// MUST be the first thing setup() does: holds the power latch on.  Without it
// the board switches off as soon as the PWR button is released (on battery).
void holdOn();

void begin();

int batteryPercent();     // 1..100, stepped like Waveshare's factory firmware
float batteryVolts();
bool isCharging();

// Switch the board off (PWR long press).  On USB power the board cannot
// actually switch off, so this falls back to deep sleep until a button press.
void off();

// Deep sleep for `seconds` (0 = until a button is pressed).  Any button wakes
// it early.  The power latch is held on throughout.  Does not return: the
// firmware starts again from setup() on wake.
void deepSleep(uint64_t seconds);

enum class WakeReason { PowerOn, Timer, Button, Other };
WakeReason wakeReason();

}  // namespace power
