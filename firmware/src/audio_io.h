// Microphones in, speaker out.
//
// Two ES7210 microphones arrive over I2S as stereo 16 kHz / 16-bit and are
// averaged to mono (requirements 5.2).  The ES8311 + amplifier play the beeps
// and the reminder chirrup (requirements section 7).
#pragma once

#include <Arduino.h>

#include "sg_core.h"

namespace audio_io {

// Set up both codecs and start the microphone task.  False if a chip did not answer.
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
