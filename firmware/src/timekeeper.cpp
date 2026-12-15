#include "timekeeper.h"

#include <Preferences.h>
#include <esp_sntp.h>
#include <sys/time.h>

#include "rtc_chip.h"

namespace {

// ESP32 memory that is NOT cleared by a restart or deep sleep, only by losing
// power.  After power loss it holds rubbish, so the magic number will not match.
RTC_NOINIT_ATTR uint32_t g_clockMagic;
const uint32_t kClockSetMagic = 0xC10C5E7u;
const time_t kYear2024 = 1704067200;  // any real time is later than this

uint32_t g_bootCount = 0;
bool g_fromChip = false;

}  // namespace

namespace timekeeper {

void begin(const char* timezone) {
    setenv("TZ", timezone, 1);
    tzset();

    // Ask the clock chip.  If it kept time, use it.
    int64_t chipTime = 0;
    if (rtc_chip::read(&chipTime) && chipTime > kYear2024) {
        struct timeval tv = {};
        tv.tv_sec = static_cast<time_t>(chipTime);
        settimeofday(&tv, nullptr);
        g_clockMagic = kClockSetMagic;
        g_fromChip = true;
    }
    // Otherwise the ESP32's own clock is still right after a deep sleep (the
    // magic number says so), and wrong after a power loss.

    Preferences flash;
    flash.begin("soundgeezer", false);
    g_bootCount = flash.getUInt("boots", 0) + 1;
    flash.putUInt("boots", g_bootCount);
    flash.end();
}

void setTimezone(const char* timezone) {
    setenv("TZ", timezone, 1);
    tzset();
}

bool clockValid() { return g_clockMagic == kClockSetMagic && time(nullptr) > kYear2024; }
bool fromChip() { return g_fromChip; }

bool syncFromNtp(const char* timezone, uint32_t timeoutMs) {
    // "Not synced yet", so we can tell when a fresh answer arrives.
    sntp_set_sync_status(SNTP_SYNC_STATUS_RESET);
    configTzTime(timezone, "pool.ntp.org", "time.google.com");
    uint32_t start = millis();
    while (millis() - start < timeoutMs) {
        if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED && time(nullptr) > kYear2024) {
            g_clockMagic = kClockSetMagic;
            rtc_chip::write(static_cast<int64_t>(time(nullptr)));  // correct the clock chip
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
