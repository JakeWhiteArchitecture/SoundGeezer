#include "buttons.h"

#include "pins.h"

namespace {

const uint32_t kDebounceMs = 25;
const uint32_t kLongPressMs = 1500;

void updateOne(Button& b, uint32_t now) {
    b.pressed = b.released = b.clicked = b.longPressed = false;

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
    }

    b.heldMs = b.down ? now - b.downAt_ : 0;
    if (b.down && !b.longSent_ && b.heldMs >= kLongPressMs) {
        b.longSent_ = true;
        b.longPressed = true;
    }
}

}  // namespace

namespace buttons {

Button boot, pwr, plus;

void begin() {
    boot.pin = PIN_BTN_BOOT;
    pwr.pin = PIN_BTN_PWR;
    plus.pin = PIN_BTN_PLUS;
    for (Button* b : {&boot, &pwr, &plus}) pinMode(b->pin, INPUT_PULLUP);
}

void update() {
    uint32_t now = millis();
    updateOne(boot, now);
    updateOne(pwr, now);
    updateOne(plus, now);
}

bool anyDown() { return boot.down || pwr.down || plus.down; }
bool anyPressed() { return boot.pressed || pwr.pressed || plus.pressed; }

}  // namespace buttons
