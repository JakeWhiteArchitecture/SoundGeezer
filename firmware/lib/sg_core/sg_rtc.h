// The clock chip (PCF85063) keeps the time while the board is off.  This file
// is the arithmetic for it: turning the chip's seven time registers into a
// time and back.  No hardware here, so it is tested on a normal computer.
//
// The chip always holds UTC.  Local time is worked out from the timezone
// setting, the same as for time from the internet.
#pragma once

#include <stdint.h>

namespace sg {

struct RtcTime {
    int year = 2000;  // full year, e.g. 2026
    int month = 1;    // 1..12
    int day = 1;      // 1..31
    int hour = 0;     // 0..23
    int minute = 0;
    int second = 0;
};

// The chip stores numbers as "binary coded decimal": 0x59 means fifty-nine.
inline uint8_t toBcd(int value) { return static_cast<uint8_t>(((value / 10) << 4) | (value % 10)); }
inline int fromBcd(uint8_t bcd) { return (bcd >> 4) * 10 + (bcd & 0x0F); }

// Days since 1 January 1970 for a calendar date (handles leap years).
inline int64_t daysFromCivil(int year, int month, int day) {
    year -= month <= 2;
    const int64_t era = (year >= 0 ? year : year - 399) / 400;
    const int yoe = static_cast<int>(year - era * 400);
    const int doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

inline int64_t unixFromRtc(const RtcTime& t) {
    return daysFromCivil(t.year, t.month, t.day) * 86400 + t.hour * 3600 + t.minute * 60 + t.second;
}

inline RtcTime rtcFromUnix(int64_t unixSeconds) {
    int64_t days = unixSeconds / 86400;
    int64_t rest = unixSeconds % 86400;
    if (rest < 0) {
        rest += 86400;
        days -= 1;
    }
    // The reverse of daysFromCivil.
    days += 719468;
    const int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    const int doe = static_cast<int>(days - era * 146097);
    const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int mp = (5 * doy + 2) / 153;
    RtcTime t;
    t.day = doy - (153 * mp + 2) / 5 + 1;
    t.month = mp < 10 ? mp + 3 : mp - 9;
    t.year = static_cast<int>(yoe + era * 400) + (t.month <= 2 ? 1 : 0);
    t.hour = static_cast<int>(rest / 3600);
    t.minute = static_cast<int>((rest % 3600) / 60);
    t.second = static_cast<int>(rest % 60);
    return t;
}

// 0 = Sunday ... 6 = Saturday (the chip wants this, we never read it back).
inline int weekdayFromUnix(int64_t unixSeconds) {
    int64_t days = unixSeconds / 86400;
    if (unixSeconds % 86400 < 0) days -= 1;
    return static_cast<int>(((days % 7) + 11) % 7);  // 1 Jan 1970 was a Thursday (4)
}

const int kPcf85063TimeRegister = 0x04;  // first of the seven time registers
const int kPcf85063TimeBytes = 7;        // seconds, minutes, hours, day, weekday, month, year

// Turn the seven registers into a time.  Returns false if the chip says its
// clock stopped (it lost power), or if the numbers make no sense.  A false
// here means "the time is unknown", which the rest of the firmware treats
// carefully: NOCLOCK names, no purge, no chirrup.
inline bool decodePcf85063(const uint8_t reg[kPcf85063TimeBytes], RtcTime* out) {
    if (reg[0] & 0x80) return false;  // "oscillator stopped" flag
    RtcTime t;
    t.second = fromBcd(reg[0] & 0x7F);
    t.minute = fromBcd(reg[1] & 0x7F);
    t.hour = fromBcd(reg[2] & 0x3F);
    t.day = fromBcd(reg[3] & 0x3F);
    t.month = fromBcd(reg[5] & 0x1F);
    t.year = 2000 + fromBcd(reg[6]);
    if (t.second > 59 || t.minute > 59 || t.hour > 23) return false;
    if (t.day < 1 || t.day > 31 || t.month < 1 || t.month > 12) return false;
    *out = t;
    return true;
}

// The seven registers for a time.  Writing them also clears the
// "oscillator stopped" flag.  Only years 2000..2099 fit in the chip.
inline void encodePcf85063(int64_t unixSeconds, uint8_t reg[kPcf85063TimeBytes]) {
    const RtcTime t = rtcFromUnix(unixSeconds);
    reg[0] = toBcd(t.second);  // top bit 0 = clock running
    reg[1] = toBcd(t.minute);
    reg[2] = toBcd(t.hour);
    reg[3] = toBcd(t.day);
    reg[4] = static_cast<uint8_t>(weekdayFromUnix(unixSeconds));
    reg[5] = toBcd(t.month);
    reg[6] = toBcd(t.year % 100);
}

}  // namespace sg
