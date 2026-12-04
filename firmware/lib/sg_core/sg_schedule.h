// When to wake up next (requirements 6.1, 6.6).
#pragma once

#include <stdint.h>
#include <stdlib.h>

namespace sg {

constexpr int kSecondsPerDay = 24 * 3600;

// "12:00" -> 720.  Returns -1 for anything that is not a real time of day.
inline int parseHHMM(const char* text) {
    if (text == nullptr) return -1;
    char* end = nullptr;
    long hours = strtol(text, &end, 10);
    if (end == text || *end != ':') return -1;
    const char* minuteText = end + 1;
    long minutes = strtol(minuteText, &end, 10);
    if (end == minuteText || *end != '\0') return -1;
    if (hours < 0 || hours > 23 || minutes < 0 || minutes > 59) return -1;
    return static_cast<int>(hours * 60 + minutes);
}

// Seconds from now until the next scheduled sync.
//   secondOfDay   local time now, as seconds since midnight
//   syncMinutes   the sync times, as minutes since midnight
//   guardSeconds  a sync time closer than this counts as "now" and is skipped,
//                 so waking a few seconds early does not cause a second sync.
inline int secondsUntilNextSync(int secondOfDay, const int* syncMinutes, int count, int guardSeconds = 120) {
    int best = kSecondsPerDay;  // with no sync times at all: check again tomorrow
    for (int i = 0; i < count; i++) {
        int wait = syncMinutes[i] * 60 - secondOfDay;
        if (wait < 0) wait += kSecondsPerDay;             // already passed today: tomorrow's
        if (wait <= guardSeconds) wait += kSecondsPerDay;  // happening right now: skip it
        if (wait < best) best = wait;
    }
    return best;
}

// After a failed sync: how long to wait before trying again, or -1 to give up
// until the next scheduled time.  With the defaults (30, 120) a failed 12:00
// sync is retried at 12:30, 13:00, 13:30 and 14:00, then left until 00:00.
inline int retryDelaySeconds(int retriesAlreadyDone, int retryIntervalMin, int retryWindowMin) {
    if (retryIntervalMin <= 0) return -1;
    if ((retriesAlreadyDone + 1) * retryIntervalMin > retryWindowMin) return -1;
    return retryIntervalMin * 60;
}

// Is `minuteOfDay` inside quiet hours?  Handles ranges that cross midnight
// (22:00 -> 07:00).  Equal start and end means "no quiet hours".
inline bool inQuietHours(int minuteOfDay, int quietStartMin, int quietEndMin) {
    if (quietStartMin < 0 || quietEndMin < 0 || quietStartMin == quietEndMin) return false;
    if (quietStartMin < quietEndMin) return minuteOfDay >= quietStartMin && minuteOfDay < quietEndMin;
    return minuteOfDay >= quietStartMin || minuteOfDay < quietEndMin;
}

// Seconds until quiet hours end (0 if we are not in them).
inline int secondsUntilQuietEnds(int secondOfDay, int quietStartMin, int quietEndMin) {
    if (!inQuietHours(secondOfDay / 60, quietStartMin, quietEndMin)) return 0;
    int wait = quietEndMin * 60 - secondOfDay;
    if (wait <= 0) wait += kSecondsPerDay;
    return wait;
}

}  // namespace sg
