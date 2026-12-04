// Microphone in, speaker out.
//
// One ES8311 chip does both.  Sound from the single microphone arrives over
// I2S at 16 kHz / 16-bit (requirements 5.2).  The same chip and a small
// amplifier play the beeps and the reminder chirrup (requirements section 7).
#pragma once

#include <Arduino.h>

#include "sg_core.h"

namespace audio_io {

// Set up the sound chip and start the microphone task.  Needs power::begin()
// and Wire.begin() first.  False if the chip did not answer.
bool begin();

// While "capturing", microphone audio is pushed into this ring buffer.
sg::RingBuffer& ring();
void setCapturing(bool on);

// How loud the microphone is right now, 0..100 (for the self-test level bar).
int micLevelPercent();

// --- sounds ---
void beepStart();     // short beep: recording started
void beepStop();      // double beep: recording stopped
void toneSuccess();   // rising tone: sync worked
void toneFailure();   // low tone: something went wrong
void chirrup();       // two quick rising trills: a deadline has passed

}  // namespace audio_io
