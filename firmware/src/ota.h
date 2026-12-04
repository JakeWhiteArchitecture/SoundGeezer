// Over-the-air firmware updates (requirements section 9, phase 1).
//
// After a sync the device stays on Wi-Fi for a short "window".  During it,
// new firmware can be sent with:   pio run -e soundgeezer_ota -t upload
// Needs "ota_password" in the settings; without one, OTA stays off.
#pragma once

#include <Arduino.h>

namespace ota {

// Open the window.  False if OTA is switched off or Wi-Fi is not connected.
bool openWindow(uint32_t seconds);

// Call every pass of loop() while the window is open.
void handle();

bool windowOpen();
bool updating();          // an update is arriving right now
int progressPercent();
uint32_t secondsLeft();
void closeWindow();

}  // namespace ota
