#include "ota.h"

#include <ArduinoOTA.h>
#include <WiFi.h>

#include "settings.h"
#include "storage.h"

namespace {

bool g_open = false;
bool g_updating = false;
int g_percent = 0;
uint32_t g_closesAtMs = 0;

}  // namespace

namespace ota {

bool openWindow(uint32_t seconds) {
    const Settings& s = settings::get();
    if (s.otaPassword.length() == 0 || seconds == 0 || WiFi.status() != WL_CONNECTED) return false;

    ArduinoOTA.setHostname("soundgeezer");
    ArduinoOTA.setPassword(s.otaPassword.c_str());
    ArduinoOTA.onStart([]() {
        g_updating = true;
        g_percent = 0;
        storage::log("OTA update starting");
    });
    ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
        g_percent = total ? static_cast<int>(done * 100ULL / total) : 0;
    });
    ArduinoOTA.onEnd([]() { storage::log("OTA update finished, restarting"); });
    ArduinoOTA.onError([](ota_error_t error) {
        g_updating = false;
        storage::log("OTA update failed (error %d)", static_cast<int>(error));
    });
    ArduinoOTA.begin();

    g_open = true;
    g_closesAtMs = millis() + seconds * 1000UL;
    return true;
}

void handle() {
    if (!g_open) return;
    ArduinoOTA.handle();
    // Never close the window half-way through an update.
    if (!g_updating && static_cast<int32_t>(millis() - g_closesAtMs) >= 0) closeWindow();
}

bool windowOpen() { return g_open; }
bool updating() { return g_updating; }
int progressPercent() { return g_percent; }

uint32_t secondsLeft() {
    if (!g_open) return 0;
    int32_t left = static_cast<int32_t>(g_closesAtMs - millis());
    return left > 0 ? left / 1000 : 0;
}

void closeWindow() {
    if (!g_open) return;
    ArduinoOTA.end();
    g_open = false;
    g_updating = false;
}

}  // namespace ota
