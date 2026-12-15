// The clock (requirements 6.5).
//
// The board has a clock chip that keeps time from the battery, even when the
// board is switched off.  At start-up the time is read from it.  At each sync
// the time is checked against the internet (NTP) and the chip is corrected.
//
// If the chip says it lost power (flat or unplugged battery), the time is
// unknown until the next successful sync: `clockValid()` is false, recordings
// get NOCLOCK names, and nothing is purged or chirruped.
#pragma once

#include <Arduino.h>
#include <time.h>

namespace timekeeper {

// Call once at start-up, after Wire.begin().  Sets the timezone, reads the
// clock chip and bumps the boot counter.
void begin(const char* timezone);

// Change the timezone later (the settings were re-read from a new card).
void setTimezone(const char* timezone);

// Do we know what time it is?
bool clockValid();

// Did the time come from the clock chip at this start-up?  (For the log.)
bool fromChip();

// Ask the internet for the time.  Wi-Fi must be connected.  True on success.
bool syncFromNtp(const char* timezone, uint32_t timeoutMs = 10000);

int64_t nowUnix();
struct tm localNow();
int secondOfDay();   // local time, seconds since midnight
int minuteOfDay();

// Counts every start-up, kept in flash so it survives a flat battery.
uint32_t bootCount();

}  // namespace timekeeper
