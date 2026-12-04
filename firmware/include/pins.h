// Pin numbers for the Waveshare ESP32-S3-ePaper-1.54, hardware version V2.
//
// Taken from Waveshare's demo code and schematic - docs/HARDWARE.md says
// which file each one came from.  Not yet checked on a real board.
#pragma once

// --- Buttons (pressed = LOW) ---
#define PIN_BTN_BOOT 0   // hold to record a to-do
#define PIN_BTN_PWR 18   // click = long recording, double click = sync, hold = off

// --- Power ---
#define PIN_POWER_HOLD 17   // HIGH = stay switched on (battery power latch)
#define PIN_BATTERY_ADC 4   // battery voltage = reading x 2
#define PIN_EPD_POWER 6     // LOW = e-paper screen powered
#define PIN_AUDIO_POWER 42  // LOW = sound chip and amplifier powered
#define PIN_LED 3           // LOW = green light on
#define PIN_RTC_INT 5       // clock chip alarm (not used yet)

// --- E-paper screen: 200x200 black and white, SPI ---
#define PIN_EPD_BUSY 8   // HIGH while the screen is busy updating
#define PIN_EPD_RST 9
#define PIN_EPD_DC 10
#define PIN_EPD_CS 11
#define PIN_EPD_SCK 12
#define PIN_EPD_MOSI 13

// --- I2C: sound chip, clock chip, temperature sensor ---
#define PIN_I2C_SDA 47
#define PIN_I2C_SCL 48
#define I2C_ADDR_ES8311 0x18    // sound chip: microphone in, speaker out
#define I2C_ADDR_PCF85063 0x51  // clock chip
#define I2C_ADDR_SHTC3 0x70     // temperature and humidity (not used)

// --- I2S audio (one ES8311 chip does both directions) ---
#define PIN_I2S_MCLK 14
#define PIN_I2S_BCLK 15
#define PIN_I2S_WS 38
#define PIN_I2S_DIN 16     // from the microphone
#define PIN_I2S_DOUT 45    // to the speaker
#define PIN_SPEAKER_AMP 46 // HIGH = amplifier on

// --- microSD card (SD_MMC with one data wire) ---
#define PIN_SD_CLK 39
#define PIN_SD_CMD 41
#define PIN_SD_D0 40
