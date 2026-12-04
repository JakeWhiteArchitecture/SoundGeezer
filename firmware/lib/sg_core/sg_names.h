// File names on the SD card (requirements 5.3, 6.2, 6.3).
#pragma once

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

namespace sg {

constexpr size_t kMaxName = 64;

// "TODO_20261201_143210.wav", or "TODO_NOCLOCK_<boot>_<millis>.wav" when the
// clock has not been set since power was lost.
inline void formatRecordingName(char* out, size_t outSize, bool meeting, bool clockValid,
                                const struct tm& local, uint32_t bootCount, uint32_t millisNow) {
    const char* prefix = meeting ? "MEET" : "TODO";
    if (clockValid) {
        snprintf(out, outSize, "%s_%04d%02d%02d_%02d%02d%02d.wav", prefix, local.tm_year + 1900,
                 local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec);
    } else {
        snprintf(out, outSize, "%s_NOCLOCK_%lu_%lu.wav", prefix, static_cast<unsigned long>(bootCount),
                 static_cast<unsigned long>(millisNow));
    }
}

inline bool isMeetingName(const char* name) { return strncmp(name, "MEET_", 5) == 0; }
inline bool isTodoName(const char* name) { return strncmp(name, "TODO_", 5) == 0; }

// What goes in the X-Recorded-Type header.
inline const char* recordedTypeFor(const char* name) { return isMeetingName(name) ? "meeting" : "todo"; }

inline bool endsWithWav(const char* name) {
    size_t n = strlen(name);
    return n > 4 && strcmp(name + n - 4, ".wav") == 0;
}

// The part of the name that sorts by time ("20261201_143210.wav"), so that
// "oldest first" does not put every MEET_ before every TODO_.
inline const char* sortKey(const char* name) {
    return (isMeetingName(name) || isTodoName(name)) ? name + 5 : name;
}

// Trash names carry the time they were moved: "<unix-time>__<original-name>".
inline void formatTrashName(char* out, size_t outSize, int64_t unixMoved, const char* original) {
    snprintf(out, outSize, "%lld__%s", static_cast<long long>(unixMoved), original);
}

// Read the move time back out of a trash name.  False if it is not a trash name.
inline bool parseTrashMoveTime(const char* name, int64_t* unixMoved) {
    int64_t value = 0;
    int digits = 0;
    const char* p = name;
    while (*p >= '0' && *p <= '9') {
        value = value * 10 + (*p - '0');
        p++;
        if (++digits > 12) return false;
    }
    if (digits == 0 || p[0] != '_' || p[1] != '_' || p[2] == '\0') return false;
    *unixMoved = value;
    return true;
}

}  // namespace sg
