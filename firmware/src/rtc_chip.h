// The clock chip (PCF85063).  It has its own tiny supply from the battery,
// so it keeps the time while the board is switched off or asleep.
// The arithmetic lives in lib/sg_core/sg_rtc.h, where it is tested.
#pragma once

#include <Arduino.h>

namespace rtc_chip {

// Read the time (seconds since 1970, UTC).  False if the chip does not
// answer, or says its clock stopped because it lost power.
bool read(int64_t* unixSeconds);

// Set the chip's time.  False if the chip does not answer.
bool write(int64_t unixSeconds);

}  // namespace rtc_chip
