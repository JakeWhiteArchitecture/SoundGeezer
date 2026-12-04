#include "timekeeper.h"

#include <Preferences.h>

namespace {

// RTC memory that is NOT cleared by a restart or deep sleep, only by losing
// power.  After power loss it holds rubbish, so the magic number will not match.
RTC_NOINIT_ATTR uint32_t g_clockMagic;
const uint32_t kClockSetMagic = 0xC10C5E7u;
const time_t kYear2024 = 1704067200;  // any real time is later than this

uint32_t g_bootCount = 0;

}  // namespace

namespace timekeeper {

void begin(const char* timezone) {
    setenv("TZ", timezone, 1);
    tzset();

    Preferences flash;
    flash.begin("soundgeezer", false);
    g_bootCount = flash.getUInt("boots", 0) + 1;
    flash.putUInt("boots", g_bootCount);
    flash.end();
}

bool clockValid() { return g_clockMagic == kClockSetMagic && time(nullptr) > kYear2024; }

bool syncFromNtp(const char* timezone, uint32_t timeoutMs) {
    configTzTime(timezone, "pool.ntp.org", "time.google.com");
    uint32_t start = millis();
    while (millis() - start < timeoutMs) {
        if (time(nullptr) > kYear2024) {
            g_clockMagic = kClockSetMagic;
            return true;
        }
        delay(200);
    }
    return false;
}

int64_t nowUnix() { return static_cast<int64_t>(time(nullptr)); }

struct tm localNow() {
    time_t now = time(nullptr);
    struct tm local;
    localtime_r(&now, &local);
    return local;
}

int secondOfDay() {
    struct tm t = localNow();
    return t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec;
}

int minuteOfDay() { return secondOfDay() / 60; }

uint32_t bootCount() { return g_bootCount; }

}  // namespace timekeeper
