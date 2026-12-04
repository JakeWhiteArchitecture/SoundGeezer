#include "power.h"

#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>

#include "pins.h"

namespace {

const gpio_num_t kHoldPin = static_cast<gpio_num_t>(PIN_POWER_HOLD);
const uint64_t kButtonMask =
    (1ULL << PIN_BTN_BOOT) | (1ULL << PIN_BTN_PWR) | (1ULL << PIN_BTN_PLUS);

}  // namespace

namespace power {

void holdOn() {
    // Set the level BEFORE making the pin an output, so it never dips low.
    digitalWrite(PIN_POWER_HOLD, HIGH);
    pinMode(PIN_POWER_HOLD, OUTPUT);
    digitalWrite(PIN_POWER_HOLD, HIGH);
    // After deep sleep the pin was frozen high; it is now safe to unfreeze it.
    gpio_hold_dis(kHoldPin);
    gpio_deep_sleep_hold_dis();
}

void begin() {
    pinMode(PIN_CHARGING, INPUT_PULLUP);
    analogSetPinAttenuation(PIN_BATTERY_ADC, ADC_11db);
}

float batteryVolts() {
    // The board halves-and-a-bit the battery voltage; the demo multiplies by 3.
    uint32_t mv = 0;
    for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_BATTERY_ADC);
    return (mv / 8) * 3.0f / 1000.0f;
}

int batteryPercent() {
    float v = batteryVolts();
    if (v < 3.52f) return 1;
    if (v < 3.64f) return 20;
    if (v < 3.76f) return 40;
    if (v < 3.88f) return 60;
    if (v < 4.00f) return 80;
    return 100;
}

bool isCharging() { return digitalRead(PIN_CHARGING) == LOW; }

void off() {
    digitalWrite(PIN_POWER_HOLD, LOW);  // on battery, the board dies here
    delay(1500);
    // Still alive, so we are on USB power.  Sleep until a button is pressed.
    deepSleep(0);
}

void deepSleep(uint64_t seconds) {
    // Keep the power latch high while the chip is asleep.
    digitalWrite(PIN_POWER_HOLD, HIGH);
    gpio_hold_en(kHoldPin);
    gpio_deep_sleep_hold_en();

    // Any button (they pull the pin LOW) wakes the chip.
    for (int pin : {PIN_BTN_BOOT, PIN_BTN_PWR, PIN_BTN_PLUS}) {
        rtc_gpio_pullup_en(static_cast<gpio_num_t>(pin));
        rtc_gpio_pulldown_dis(static_cast<gpio_num_t>(pin));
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

}  // namespace power
