// The clock (requirements 6.5).
//
// There is no trusted clock chip, so the time comes from the internet (NTP)
// at each sync and is kept by the ESP32 while it sleeps.  After a flat battery
// the time is unknown until the next successful sync: `clockValid()` is false,
// recordings get NOCLOCK names, and nothing is purged or chirruped.
#pragma once

#include <Arduino.h>
#include <time.h>

namespace timekeeper {

// Call once at start-up.  Sets the timezone and bumps the boot counter.
void begin(const char* timezone);

// Has the clock been set since power was last lost?
bool clockValid();

// Ask the internet for the time.  Wi-Fi must be connected.  True on success.
bool syncFromNtp(const char* timezone, uint32_t timeoutMs = 10000);

int64_t nowUnix();
struct tm localNow();
int secondOfDay();   // local time, seconds since midnight
int minuteOfDay();

// Counts every start-up, kept in flash so it survives a flat battery.
uint32_t bootCount();

}  // namespace timekeeper
