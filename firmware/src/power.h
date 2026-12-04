// Power: the on/off latch, the switched supplies, the battery, the green
// light and deep sleep.  See docs/HARDWARE.md.
#pragma once

#include <Arduino.h>

namespace power {

// MUST be the first thing setup() does: holds the power latch on.  Without it
// the board switches off as soon as the PWR button is released (on battery).
void holdOn();

// Switches on the supplies for the screen and the sound chip.  Call before
// anything uses the screen or the I2C bus.
void begin();

int batteryPercent();   // 1..100 in coarse steps
float batteryVolts();

void screenSupply(bool on);  // the e-paper keeps its picture with this off
void audioSupply(bool on);
void led(bool on);           // the green light beside the USB socket

// Switch the board off (PWR long press).  On USB power the board cannot
// actually switch off, so this falls back to deep sleep until a button press.
void off();

// Deep sleep for `seconds` (0 = until a button is pressed).  Either button
// wakes it early.  The power latch is held on throughout.  Does not return:
// the firmware starts again from setup() on wake.
void deepSleep(uint64_t seconds);

enum class WakeReason { PowerOn, Timer, Button, Other };
WakeReason wakeReason();
bool wokenByBootButton();  // deep sleep was ended by a press of BOOT

}  // namespace power
