// The 240x240 screen (requirements section 7).
//
// PHASE 1: plain text.  Every screen is one "face" (a mood, shown as a colour)
// plus a title, two lines of detail and a status line.
// PHASE 2 replaces the drawing inside screen.cpp with the real faces - the
// rest of the firmware already says which face it wants, so nothing else
// needs to change.
#pragma once

#include <Arduino.h>

enum class Face {
    Idle,           // asleep / waiting
    TodoListening,  // recording a to-do
    LongRecording,  // recording a meeting or note
    Syncing,
    AllSynced,
    Error,          // card full, sync failed
    Reminder,       // a deadline has passed
    NoCard,
};

namespace screen {

bool begin();
void backlight(bool on);

// Show a face.  Only redraws when something has changed, so it is safe to
// call on every pass of loop().
void show(Face face, const char* title, const char* line1 = "", const char* line2 = "");

// Small text along the bottom: battery, files waiting, time, overdue count.
void status(const char* text);

// A horizontal bar, 0..100 (microphone level in the self-test).
void levelBar(int percent);

}  // namespace screen
