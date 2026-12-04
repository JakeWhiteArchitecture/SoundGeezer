// Settings (requirements section 4).
//
// Where they come from, in order:
//   1. /config.json on the SD card
//   2. the last good config.json this device saw (kept in flash)
//   3. the fallback built into the firmware (include/secrets.h)
// So the device can still join Wi-Fi with no card fitted.
#pragma once

#include <Arduino.h>

struct WifiNetwork {
    String ssid;
    String password;
};

struct Settings {
    static const int kMaxWifi = 5;
    static const int kMaxSyncTimes = 4;

    WifiNetwork wifi[kMaxWifi];
    int wifiCount = 0;

    String lanServerUrl;  // tried first
    String serverUrl;     // fallback (internet)
    String token;
    String timezone = "GMT0BST,M3.5.0/1,M10.5.0";  // UK time with daylight saving

    int syncMinutes[kMaxSyncTimes] = {12 * 60, 0};  // 12:00 and 00:00
    int syncCount = 2;
    int retryIntervalMin = 30;
    int retryWindowMin = 120;
    int trashHours = 24;

    int quietStartMin = 22 * 60;  // no chirrups 22:00 - 07:00
    int quietEndMin = 7 * 60;

    String otaPassword;   // empty = over-the-air updates off
    int otaWindowS = 120;

    String source = "defaults";  // where these settings came from (for the log)
};

namespace settings {

// Load the settings.  `sdMounted` says whether the card can be read.
void load(bool sdMounted);

const Settings& get();

}  // namespace settings
