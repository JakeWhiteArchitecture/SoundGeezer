// The two buttons (requirements 5.1).
#pragma once

#include <Arduino.h>

#include "sg_core.h"

struct Button {
    uint8_t pin = 0;

    // These are true for ONE call of buttons::update() only:
    bool pressed = false;      // just went down
    bool released = false;     // just came up
    bool clicked = false;      // came up after a short press (straight away)
    bool longPressed = false;  // has now been held for the long-press time
    bool singleClick = false;  // one click, and no second one followed
    bool doubleClick = false;  // two quick clicks

    bool down = false;         // is it held right now?
    uint32_t heldMs = 0;       // how long it has been held

    // internal
    bool armed_ = false;       // false until the button has been seen released once
    bool raw_ = false;
    bool longSent_ = false;
    uint32_t changedAt_ = 0;
    uint32_t downAt_ = 0;
    sg::ClickCounter clicks_;
};

namespace buttons {

extern Button boot;  // hold to record a to-do
extern Button pwr;   // click: long recording.  Double click: sync.  Hold: off.

void begin();
void update();      // call every pass of loop()
bool anyDown();
bool anyPressed();  // a button went down on this pass

// Forget the press that is happening now: nothing more is reported for a
// button until it has been let go.  Used when a press only dismissed a message.
void swallow();

// The device was woken from sleep by a press of BOOT that is still held:
// treat it as a normal press instead of ignoring it.
bool adoptHeldBoot();

}  // namespace buttons
