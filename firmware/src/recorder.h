// Recording to the SD card (requirements 5.2 - 5.4).
//
//   start()   begin a to-do or a long recording
//   service() call often from loop(): moves audio from the buffer to the card
//   stop()    finish: fix the WAV header and move the file to /outbox/
#pragma once

#include <Arduino.h>

namespace recorder {

enum class Kind { Todo, Long };

enum class StopResult {
    Saved,      // the file is now in /outbox/
    TooShort,   // a to-do under 1 second: nothing was ever written
    Failed,     // the card could not be written (the file, if any, is kept)
};

// False if there is no card or the card is full (even after emptying the trash).
bool start(Kind kind);

// Returns false if recording had to stop by itself (card full or write error).
bool service();

StopResult stop();

bool isRecording();
Kind kind();
uint32_t elapsedSeconds();
const char* fileName();  // the file being written, or the last one written

}  // namespace recorder
