#include "buttons.h"

#include "pins.h"

namespace {

const uint32_t kDebounceMs = 25;
const uint32_t kLongPressMs = 1500;

void updateOne(Button& b, uint32_t now) {
    b.pressed = b.released = b.clicked = b.longPressed = false;
    b.singleClick = b.doubleClick = false;

    bool raw = digitalRead(b.pin) == LOW;
    if (raw != b.raw_) {
        b.raw_ = raw;
        b.changedAt_ = now;
    }
    if (now - b.changedAt_ < kDebounceMs) return;  // still bouncing

    // A button that is already held when the device starts (the PWR press that
    // switched it on) is ignored until it has been let go.
    if (!b.armed_) {
        if (!raw) b.armed_ = true;
        return;
    }

    if (raw && !b.down) {
        b.down = true;
        b.pressed = true;
        b.downAt_ = now;
        b.longSent_ = false;
    } else if (!raw && b.down) {
        b.down = false;
        b.released = true;
        b.clicked = !b.longSent_;
        if (b.clicked) b.clicks_.onClick(now);
    }

    b.heldMs = b.down ? now - b.downAt_ : 0;
    if (b.down && !b.longSent_ && b.heldMs >= kLongPressMs) {
        b.longSent_ = true;
        b.longPressed = true;
        b.clicks_.reset();
    }

    int clicks = b.clicks_.poll(now, b.down);
    b.singleClick = clicks == 1;
    b.doubleClick = clicks == 2;
}

void swallowOne(Button& b) {
    b.armed_ = false;  // wait until it has been let go
    b.down = false;
    b.heldMs = 0;
    b.clicks_.reset();
}

}  // namespace

namespace buttons {

Button boot, pwr;

void begin() {
    boot.pin = PIN_BTN_BOOT;
    pwr.pin = PIN_BTN_PWR;
    for (Button* b : {&boot, &pwr}) pinMode(b->pin, INPUT_PULLUP);
}

void update() {
    uint32_t now = millis();
    updateOne(boot, now);
    updateOne(pwr, now);
}

bool anyDown() { return boot.down || pwr.down; }
bool anyPressed() { return boot.pressed || pwr.pressed; }

void swallow() {
    swallowOne(boot);
    swallowOne(pwr);
}

bool adoptHeldBoot() {
    if (digitalRead(boot.pin) != LOW) return false;
    uint32_t now = millis();
    boot.armed_ = true;
    boot.raw_ = true;
    boot.changedAt_ = now - kDebounceMs;
    boot.down = true;
    boot.downAt_ = now;
    boot.longSent_ = false;
    return true;
}

}  // namespace buttons
