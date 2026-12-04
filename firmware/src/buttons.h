// The three buttons (requirements 5.1).
#pragma once

#include <Arduino.h>

struct Button {
    uint8_t pin = 0;

    // These are true for ONE call of buttons::update() only:
    bool pressed = false;    // just went down
    bool released = false;   // just came up
    bool clicked = false;    // came up after a short press
    bool longPressed = false;  // has now been held for the long-press time

    bool down = false;       // is it held right now?
    uint32_t heldMs = 0;     // how long it has been held

    // internal
    bool armed_ = false;     // false until the button has been seen released once
    bool raw_ = false;
    bool longSent_ = false;
    uint32_t changedAt_ = 0;
    uint32_t downAt_ = 0;
};

namespace buttons {

extern Button boot;  // left:   start / stop a long recording
extern Button pwr;   // middle: short = sync now, long = power off
extern Button plus;  // right:  hold to record a to-do

void begin();
void update();     // call every pass of loop()
bool anyDown();
bool anyPressed();  // any button went down on this pass

}  // namespace buttons
