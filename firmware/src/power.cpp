#include "power.h"

#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>

#include "pins.h"

namespace {

const uint64_t kButtonMask = (1ULL << PIN_BTN_BOOT) | (1ULL << PIN_BTN_PWR);

gpio_num_t gpio(int pin) { return static_cast<gpio_num_t>(pin); }

// Make a pin an output at a known level, without it ever dipping to the
// other level on the way.  Also lets go of any "freeze" left from deep sleep.
void driveOutput(int pin, int level) {
    digitalWrite(pin, level);
    pinMode(pin, OUTPUT);
    digitalWrite(pin, level);
    gpio_hold_dis(gpio(pin));
}

// Freeze a pin at a level so it stays there while the chip is asleep.
void freezeAt(int pin, int level) {
    digitalWrite(pin, level);
    gpio_hold_en(gpio(pin));
}

}  // namespace

namespace power {

void holdOn() {
    driveOutput(PIN_POWER_HOLD, HIGH);
    gpio_deep_sleep_hold_dis();
}

void begin() {
    driveOutput(PIN_LED, HIGH);          // light off
    driveOutput(PIN_SPEAKER_AMP, LOW);   // amplifier off until we play something
    driveOutput(PIN_EPD_POWER, LOW);     // screen supply on
    driveOutput(PIN_AUDIO_POWER, LOW);   // sound chip supply on
    // The sound chip shares the I2C wires with the clock chip.  Waveshare's
    // examples always power it before using I2C, so we do the same.
    delay(20);
    analogSetPinAttenuation(PIN_BATTERY_ADC, ADC_11db);
}

float batteryVolts() {
    // Two equal resistors halve the battery voltage before the chip measures it.
    uint32_t mv = 0;
    for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_BATTERY_ADC);
    return (mv / 8) * 2.0f / 1000.0f;
}

int batteryPercent() {
    // A lithium cell is about 4.2V full and 3.5V nearly empty.
    float v = batteryVolts();
    if (v < 3.52f) return 1;
    if (v < 3.64f) return 20;
    if (v < 3.76f) return 40;
    if (v < 3.88f) return 60;
    if (v < 4.00f) return 80;
    return 100;
}

void screenSupply(bool on) { digitalWrite(PIN_EPD_POWER, on ? LOW : HIGH); }
void audioSupply(bool on) { digitalWrite(PIN_AUDIO_POWER, on ? LOW : HIGH); }
void led(bool on) { digitalWrite(PIN_LED, on ? LOW : HIGH); }

void off() {
    led(false);
    digitalWrite(PIN_SPEAKER_AMP, LOW);
    audioSupply(false);
    digitalWrite(PIN_POWER_HOLD, LOW);
    // On battery, a held PWR button keeps the board alive by itself; the
    // power goes the moment it is let go.  So wait for that.
    uint32_t start = millis();
    while (digitalRead(PIN_BTN_PWR) == LOW && millis() - start < 15000) delay(10);
    delay(500);
    // Still running, so we are on USB power.  Sleep until a button is pressed.
    deepSleep(0);
}

void deepSleep(uint64_t seconds) {
    // Freeze the pins that must not float while the chip is asleep:
    freezeAt(PIN_POWER_HOLD, HIGH);   // stay switched on
    freezeAt(PIN_EPD_POWER, HIGH);    // screen supply off (the picture stays)
    freezeAt(PIN_AUDIO_POWER, HIGH);  // sound chip supply off
    freezeAt(PIN_SPEAKER_AMP, LOW);
    freezeAt(PIN_LED, HIGH);
    gpio_deep_sleep_hold_en();

    // Either button (they pull the pin LOW) wakes the chip.
    for (int pin : {PIN_BTN_BOOT, PIN_BTN_PWR}) {
        rtc_gpio_pullup_en(gpio(pin));
        rtc_gpio_pulldown_dis(gpio(pin));
    }
    esp_sleep_enable_ext1_wakeup_io(kButtonMask, ESP_EXT1_WAKEUP_ANY_LOW);

    if (seconds > 0) esp_sleep_enable_timer_wakeup(seconds * 1000000ULL);
    esp_deep_sleep_start();
}

WakeReason wakeReason() {
    switch (esp_sleep_get_wakeup_cause()) {
        case ESP_SLEEP_WAKEUP_TIMER: return WakeReason::Timer;
        case ESP_SLEEP_WAKEUP_EXT1: return WakeReason::Button;
        case ESP_SLEEP_WAKEUP_UNDEFINED: return WakeReason::PowerOn;
        default: return WakeReason::Other;
    }
}

bool wokenByBootButton() {
    return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT1 &&
           (esp_sleep_get_ext1_wakeup_status() & (1ULL << PIN_BTN_BOOT)) != 0;
}

}  // namespace power
