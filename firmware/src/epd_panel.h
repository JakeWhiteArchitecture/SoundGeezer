// The e-paper panel itself: 1.54 inch, 200x200, black and white (SSD1681).
//
// This file only knows how to push a finished picture to the glass.  What the
// picture shows is decided in screen_draw.cpp.
//
// A picture is 5000 bytes: 200 rows of 25 bytes, 8 pixels per byte, leftmost
// pixel in the top bit.  A 1 bit is WHITE, a 0 bit is BLACK.
#pragma once

#include <Arduino.h>

namespace epd {

const int kWidth = 200;
const int kHeight = 200;
const int kFrameBytes = kWidth / 8 * kHeight;  // 5000

// Set up the pins.  The screen supply must already be on.
void begin();

// Full refresh: the screen flashes black and white, then shows a clean
// picture.  Takes about 2 seconds.  Clears any ghosting.
bool fullRefresh(const uint8_t* frame);

// Partial refresh: changes the picture with no flash, in about a third of a
// second.  Leaves faint ghosts that build up, so do a full refresh now and
// then.  Does a full refresh instead if there has not been one yet.
bool partialRefresh(const uint8_t* frame);

// Put the panel to sleep before its supply is switched off.  The picture
// stays.  The next refresh wakes it again (and will be a full one).
void sleep();

}  // namespace epd
