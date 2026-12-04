// Sync with the home server (requirements section 6).
//
//   1. join a known Wi-Fi network
//   2. set the clock from the internet
//   3. upload every file in /outbox/, oldest first; a file moves to /trash/
//      ONLY when the server's SHA-256 matches the one worked out here
//   4. fetch the list of deadline reminders
//
// Wi-Fi is left ON afterwards so an over-the-air update can follow; call
// server_sync::wifiOff() when done.
#pragma once

#include <Arduino.h>

namespace server_sync {

struct Result {
    bool wifi = false;       // joined a network
    bool server = false;     // reached the server
    int total = 0;           // files that were waiting
    int confirmed = 0;       // files the server confirmed (now in /trash/)
    bool reminders = false;  // got a fresh reminder list

    bool allGood() const { return wifi && server && confirmed == total; }
};

// Called before each upload so the screen can show "3 of 5".
typedef void (*ProgressFn)(int fileNumber, int total, const char* name);

Result run(ProgressFn progress = nullptr);

bool wifiConnected();
void wifiOff();

}  // namespace server_sync
