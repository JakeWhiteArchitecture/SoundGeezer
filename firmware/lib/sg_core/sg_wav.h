// WAV file header maths (requirements 5.2, 5.4).
// Plain C++ with no Arduino in it, so it can be tested on a normal computer.
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace sg {

constexpr uint32_t kSampleRate = 16000;  // samples per second
constexpr uint16_t kBitsPerSample = 16;
constexpr uint16_t kChannels = 1;  // mono
constexpr uint32_t kBytesPerSecond = kSampleRate * kChannels * (kBitsPerSample / 8);  // 32000
constexpr size_t kWavHeaderSize = 44;

// A to-do shorter than this is an accidental tap and is never written to the card.
constexpr uint32_t kMinTodoBytes = kBytesPerSecond;  // 1 second

inline void putLe32(uint8_t* at, uint32_t v) {
    at[0] = v & 0xFF; at[1] = (v >> 8) & 0xFF; at[2] = (v >> 16) & 0xFF; at[3] = (v >> 24) & 0xFF;
}
inline void putLe16(uint8_t* at, uint16_t v) {
    at[0] = v & 0xFF; at[1] = (v >> 8) & 0xFF;
}

// Fill in the 44-byte header for a recording holding `dataBytes` of audio.
inline void writeWavHeader(uint8_t out[kWavHeaderSize], uint32_t dataBytes) {
    memcpy(out, "RIFF", 4);
    putLe32(out + 4, 36 + dataBytes);
    memcpy(out + 8, "WAVEfmt ", 8);
    putLe32(out + 16, 16);  // size of the fmt chunk
    putLe16(out + 20, 1);   // 1 = plain PCM
    putLe16(out + 22, kChannels);
    putLe32(out + 24, kSampleRate);
    putLe32(out + 28, kBytesPerSecond);
    putLe16(out + 32, kChannels * (kBitsPerSample / 8));  // bytes per sample frame
    putLe16(out + 34, kBitsPerSample);
    memcpy(out + 36, "data", 4);
    putLe32(out + 40, dataBytes);
}

// Crash repair: how many audio bytes a file of this length really holds.
// (Whole samples only, and never more than a WAV header can describe.)
inline uint32_t wavDataBytesForFileSize(uint64_t fileSize) {
    if (fileSize <= kWavHeaderSize) return 0;
    uint64_t data = fileSize - kWavHeaderSize;
    data -= data % (kBitsPerSample / 8);
    const uint64_t most = 0xFFFFFFFFull - 36;
    return static_cast<uint32_t>(data > most ? most - (most % 2) : data);
}

inline uint32_t secondsForDataBytes(uint32_t dataBytes) { return dataBytes / kBytesPerSecond; }

// The sound chip sends stereo (L,R,L,R...) even though the board has one
// microphone.  Take just one side: channel 0 = left, 1 = right.
inline void takeChannel(const int16_t* stereo, int16_t* mono, size_t frames, int channel) {
    for (size_t i = 0; i < frames; i++) mono[i] = stereo[2 * i + (channel ? 1 : 0)];
}

// Loudest sample in a block, 0..32767 (for the microphone level bar).
inline int peakLevel(const int16_t* samples, size_t count) {
    int peak = 0;
    for (size_t i = 0; i < count; i++) {
        int v = samples[i] < 0 ? -static_cast<int>(samples[i]) : samples[i];
        if (v > peak) peak = v;
    }
    return peak > 32767 ? 32767 : peak;
}

}  // namespace sg
