#include "settings.h"

#include <ArduinoJson.h>
#include <Preferences.h>
#include <SD_MMC.h>

#include "sg_core.h"

#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef SG_FALLBACK_CONFIG_JSON
#define SG_FALLBACK_CONFIG_JSON ""
#endif

namespace {

Settings g_settings;

// Read one settings document into `out`.  Returns false if it is not valid JSON.
bool parse(const String& text, Settings& out) {
    JsonDocument doc;
    if (text.length() == 0 || deserializeJson(doc, text)) return false;

    out.wifiCount = 0;
    for (JsonObject net : doc["wifi"].as<JsonArray>()) {
        if (out.wifiCount >= Settings::kMaxWifi) break;
        const char* ssid = net["ssid"] | "";
        if (strlen(ssid) == 0) continue;
        out.wifi[out.wifiCount].ssid = ssid;
        out.wifi[out.wifiCount].password = net["password"] | "";
        out.wifiCount++;
    }

    out.lanServerUrl = doc["lan_server_url"] | "";
    out.serverUrl = doc["server_url"] | "";
    out.token = doc["token"] | "";
    out.timezone = doc["timezone"] | out.timezone.c_str();
    out.retryIntervalMin = doc["retry_interval_min"] | out.retryIntervalMin;
    out.retryWindowMin = doc["retry_window_min"] | out.retryWindowMin;
    out.trashHours = doc["trash_hours"] | out.trashHours;
    out.otaPassword = doc["ota_password"] | "";
    out.otaWindowS = doc["ota_window_s"] | out.otaWindowS;

    JsonArray times = doc["sync_times"].as<JsonArray>();
    if (!times.isNull()) {
        out.syncCount = 0;
        for (JsonVariant t : times) {
            int minutes = sg::parseHHMM(t.as<const char*>());
            if (minutes >= 0 && out.syncCount < Settings::kMaxSyncTimes) out.syncMinutes[out.syncCount++] = minutes;
        }
    }

    JsonArray quiet = doc["quiet_hours"].as<JsonArray>();
    if (!quiet.isNull() && quiet.size() == 2) {
        out.quietStartMin = sg::parseHHMM(quiet[0].as<const char*>());
        out.quietEndMin = sg::parseHHMM(quiet[1].as<const char*>());
    }
    return true;
}

String readCardConfig() {
    File f = SD_MMC.open("/config.json", FILE_READ);
    if (!f) return "";
    String text = f.size() < 4000 ? f.readString() : String("");  // must fit in flash storage too
    f.close();
    return text;
}

}  // namespace

namespace settings {

void load(bool sdMounted) {
    Preferences flash;
    flash.begin("soundgeezer", false);
    g_settings = Settings();

    // 1. the SD card
    if (sdMounted) {
        String text = readCardConfig();
        if (parse(text, g_settings)) {
            g_settings.source = "SD card";
            // Remember it, so the device still works if the card is taken out.
            if (flash.getString("config", "") != text) flash.putString("config", text);
            flash.end();
            return;
        }
    }

    // 2. the last good copy
    if (parse(flash.getString("config", ""), g_settings)) {
        g_settings.source = "saved copy";
        flash.end();
        return;
    }
    flash.end();

    // 3. built into the firmware
    if (parse(String(SG_FALLBACK_CONFIG_JSON), g_settings)) {
        g_settings.source = "built-in fallback";
        return;
    }
    g_settings = Settings();  // nothing at all: defaults, no Wi-Fi
}

const Settings& get() { return g_settings; }

}  // namespace settings
