// What the screen shows (requirements section 7).
//
// This file is pure drawing: it turns a description of the screen into
// pixels on a 200x200 black-and-white canvas.  It does not touch the
// hardware, so the same code is run on a normal computer to make the preview
// pictures in docs/screens/ (see firmware/preview_screens.sh).
#pragma once

#include <Adafruit_GFX.h>

// Every screen is one "face" (a mood) plus a title, two lines of detail and
// a status line along the bottom.
enum class Face {
    Idle,           // awake, waiting
    TodoListening,  // recording a to-do
    LongRecording,  // recording a meeting or note
    Syncing,
    AllSynced,
    Error,          // card full, sync failed
    Reminder,       // a deadline has passed
    NoCard,
    Asleep,         // left on the screen while the device sleeps
    Off,            // left on the screen while the device is switched off
};

struct ScreenModel {
    Face face = Face::Idle;
    char title[24] = "";
    char line1[32] = "";
    char line2[32] = "";
    char status[40] = "";
    int bar = -1;  // 0..100 draws a level bar, -1 hides it
};

namespace screen_draw {

const uint16_t kBlack = 0;
const uint16_t kWhite = 1;

// Draw the whole screen.  Works on anything Adafruit GFX can draw on.
void draw(Adafruit_GFX& g, const ScreenModel& model);

bool sameScreen(const ScreenModel& a, const ScreenModel& b);

}  // namespace screen_draw
