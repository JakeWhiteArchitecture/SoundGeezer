// Deadline reminders on the device (requirements 6.6).
//
// The list of open to-dos with deadlines comes from the server at each sync
// and is kept in /reminders.json so it survives sleep.  The rules for WHEN to
// chirrup live in lib/sg_core/sg_reminders.h.
#pragma once

#include <Arduino.h>

#include "sg_core.h"

namespace reminder_store {

void load();                               // from the SD card, at start-up
void replaceWith(const String& serverJson);  // a fresh list from GET /reminders
sg::ReminderList& list();
void markChirped(int index);

int overdueCount();
int nextToChirp();                 // index of a reminder to chirrup for now, or -1
int64_t secondsUntilNextChirp();   // for the wake timer, or -1

}  // namespace reminder_store
