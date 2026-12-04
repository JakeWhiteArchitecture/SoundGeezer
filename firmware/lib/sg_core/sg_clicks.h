// Telling a single click from a double click.
//
// The board has only two buttons, so PWR does two jobs: one click starts a
// long recording, two quick clicks start a sync.  To know a click is NOT the
// first half of a double click we have to wait a moment after it.
#pragma once

#include <stdint.h>

namespace sg {

struct ClickCounter {
    uint32_t windowMs = 400;  // a second click must start within this time

    // Tell it about each short press as the button comes up.
    void onClick(uint32_t nowMs) {
        count_++;
        lastUpMs_ = nowMs;
    }

    // Call on every pass of the main loop.  Returns 1 for a single click,
    // 2 for a double click, 0 for "nothing yet".
    int poll(uint32_t nowMs, bool buttonDown) {
        if (count_ == 0) return 0;
        if (count_ >= 2) {
            count_ = 0;
            return 2;
        }
        // One click so far.  While the button is down again, keep waiting to
        // see how that press ends.
        if (!buttonDown && nowMs - lastUpMs_ >= windowMs) {
            count_ = 0;
            return 1;
        }
        return 0;
    }

    void reset() { count_ = 0; }

    int count_ = 0;
    uint32_t lastUpMs_ = 0;
};

}  // namespace sg
