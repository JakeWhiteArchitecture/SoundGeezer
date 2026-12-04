// The e-paper screen (requirements section 7).
//
// E-paper is slow: a change takes a third of a second, a clean redraw two
// seconds.  So the screen has its own background task.  The rest of the
// firmware just says what it wants shown and carries on; recording and
// buttons never wait for the screen.
//
// What gets drawn is in screen_draw.cpp.  How it reaches the glass is in
// epd_panel.cpp.
#pragma once

#include <Arduino.h>

#include "screen_draw.h"  // the Face names

namespace screen {

// Start the screen task.  The screen supply must be on (power::begin()).
bool begin();

// Say what the screen should show.  Returns at once; the picture follows.
// Safe to call on every pass of loop(): nothing happens unless it changed.
void show(Face face, const char* title, const char* line1 = "", const char* line2 = "");

// Text along the bottom: battery, files waiting, time.
void status(const char* text);

// A horizontal bar, 0..100 (microphone level in the self-test).  -1 hides it.
void levelBar(int percent);

// Wait until the picture on the glass is up to date (or the time runs out).
bool waitUntilShown(uint32_t timeoutMs = 6000);

// Before sleeping or switching off: finish drawing, do one clean redraw so
// the picture left behind has no ghosts, then power the screen down.  The
// picture stays on the glass with no power at all.
void powerDown();

}  // namespace screen
