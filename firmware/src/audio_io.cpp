#include "audio_io.h"

#include <ESP_I2S.h>
#include <Wire.h>
#include <math.h>

#include "es8311.h"
#include "pins.h"

namespace {

const int kFramesPerRead = 512;           // 32 ms of sound per block
const size_t kRingBytes = 1024 * 1024;    // about 32 seconds of buffer, in PSRAM
const int kSpeakerVolume = 60;            // 0..100. Moderate, to be kind to the battery.

// Microphone settings to tune on the real board (docs/HARDWARE.md):
// extra gain on top of the chip's built-in 30 dB, and which side of the
// stereo stream the microphone is on (0 = left, 1 = right).
const es8311_mic_gain_t kMicGain = ES8311_MIC_GAIN_12DB;
const int kMicChannel = 0;

I2SClass g_i2s;
sg::RingBuffer g_ring;
volatile bool g_capturing = false;
volatile int g_peak = 0;

// One chip for both directions: microphone in, speaker out.
bool setupCodec() {
    es8311_handle_t codec = es8311_create(I2C_NUM_0, I2C_ADDR_ES8311);
    if (codec == nullptr) return false;
    es8311_clock_config_t clk = {};
    clk.mclk_inverted = false;
    clk.sclk_inverted = false;
    clk.mclk_from_mclk_pin = true;
    clk.mclk_frequency = sg::kSampleRate * 256;
    clk.sample_frequency = sg::kSampleRate;
    if (es8311_init(codec, &clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16) != ESP_OK) return false;
    if (es8311_voice_volume_set(codec, kSpeakerVolume, nullptr) != ESP_OK) return false;
    if (es8311_microphone_config(codec, false /* an ordinary analogue microphone */) != ESP_OK) return false;
    return es8311_microphone_gain_set(codec, kMicGain) == ESP_OK;
}

// Runs for ever: read the microphone and pass the sound on.
void microphoneTask(void*) {
    static int16_t stereo[kFramesPerRead * 2];
    static int16_t mono[kFramesPerRead];
    for (;;) {
        size_t got = g_i2s.readBytes(reinterpret_cast<char*>(stereo), sizeof(stereo));
        size_t frames = got / 4;  // 2 channels x 2 bytes
        if (frames == 0) {
            vTaskDelay(pdMS_TO_TICKS(5));
            continue;
        }
        sg::takeChannel(stereo, mono, frames, kMicChannel);
        g_peak = sg::peakLevel(mono, frames);
        if (g_capturing) g_ring.write(reinterpret_cast<uint8_t*>(mono), frames * 2);
    }
}

// Play a tone that slides from one pitch to another.
void playSweep(float fromHz, float toHz, int ms) {
    static int16_t block[256 * 2];
    const int total = sg::kSampleRate * ms / 1000;
    float phase = 0;
    for (int done = 0; done < total;) {
        int n = min(256, total - done);
        for (int i = 0; i < n; i++) {
            float progress = static_cast<float>(done + i) / total;
            float hz = fromHz + (toHz - fromHz) * progress;
            phase += 2.0f * PI * hz / sg::kSampleRate;
            // Fade the first and last few milliseconds so it does not click.
            float fade = min(1.0f, min(progress, 1.0f - progress) * 12.0f);
            int16_t sample = static_cast<int16_t>(sinf(phase) * 9000 * fade);
            block[2 * i] = block[2 * i + 1] = sample;
        }
        g_i2s.write(reinterpret_cast<uint8_t*>(block), n * 4);
        done += n;
    }
}

void speakerOn() {
    digitalWrite(PIN_SPEAKER_AMP, HIGH);
    delay(20);
}
void speakerOff() {
    playSweep(0, 0, 40);  // a little silence to flush the last sound out
    digitalWrite(PIN_SPEAKER_AMP, LOW);
}

}  // namespace

namespace audio_io {

bool begin() {
    uint8_t* memory = static_cast<uint8_t*>(ps_malloc(kRingBytes));
    if (memory == nullptr) return false;
    g_ring.begin(memory, kRingBytes);

    // The I2S clocks must be running before the sound chip is set up.
    g_i2s.setPins(PIN_I2S_BCLK, PIN_I2S_WS, PIN_I2S_DOUT, PIN_I2S_DIN, PIN_I2S_MCLK);
    g_i2s.setTimeout(1000);
    if (!g_i2s.begin(I2S_MODE_STD, sg::kSampleRate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) return false;

    bool codecOk = setupCodec();

    xTaskCreatePinnedToCore(microphoneTask, "mic", 4096, nullptr, 5, nullptr, 0);
    return codecOk;
}

sg::RingBuffer& ring() { return g_ring; }
void setCapturing(bool on) { g_capturing = on; }

int micLevelPercent() {
    // Loudness on a rough log scale, so quiet speech still moves the bar.
    int peak = g_peak;
    if (peak < 40) return 0;
    int percent = static_cast<int>(20.0f * log10f(peak / 32767.0f) * (100.0f / 54.0f) + 100.0f);
    return constrain(percent, 0, 100);
}

void beepStart() {
    speakerOn();
    playSweep(880, 880, 70);
    speakerOff();
}

void beepStop() {
    speakerOn();
    playSweep(880, 880, 60);
    playSweep(0, 0, 60);
    playSweep(880, 880, 60);
    speakerOff();
}

void toneSuccess() {
    speakerOn();
    playSweep(600, 1200, 250);
    speakerOff();
}

void toneFailure() {
    speakerOn();
    playSweep(220, 180, 350);
    speakerOff();
}

void chirrup() {
    speakerOn();
    for (int trill = 0; trill < 2; trill++) {
        for (int i = 0; i < 4; i++) playSweep(1800 + i * 150, 2600 + i * 150, 45);
        playSweep(0, 0, 120);
    }
    speakerOff();
}

}  // namespace audio_io
