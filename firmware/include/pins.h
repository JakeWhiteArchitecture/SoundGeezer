// Pin numbers for the Waveshare ESP32-S3-LCD-1.54.
//
// All taken from Waveshare's own demo code - see docs/HARDWARE.md for which
// file each one came from.  Not yet checked on a real board.
#pragma once

// --- Buttons (pressed = LOW) ---
#define PIN_BTN_BOOT 0   // left
#define PIN_BTN_PWR 5    // middle
#define PIN_BTN_PLUS 4   // right

// --- Power ---
#define PIN_POWER_HOLD 2   // HIGH = stay switched on (battery power latch)
#define PIN_CHARGING 3     // LOW  = battery is charging
#define PIN_BATTERY_ADC 1  // battery voltage = reading x 3

// --- Display: ST7789, 240x240, SPI ---
#define PIN_LCD_MOSI 39
#define PIN_LCD_SCLK 38
#define PIN_LCD_CS 21
#define PIN_LCD_DC 45
#define PIN_LCD_RST 40
#define PIN_LCD_BACKLIGHT 46  // HIGH = on

// --- I2C: codecs and IMU ---
#define PIN_I2C_SDA 42
#define PIN_I2C_SCL 41
#define I2C_ADDR_ES7210 0x40  // microphones
#define I2C_ADDR_ES8311 0x18  // speaker

// --- I2S audio (shared by microphones and speaker) ---
#define PIN_I2S_MCLK 8
#define PIN_I2S_BCLK 9
#define PIN_I2S_WS 10
#define PIN_I2S_DIN 11    // from the ES7210 microphones
#define PIN_I2S_DOUT 12   // to the ES8311 speaker DAC
#define PIN_SPEAKER_AMP 7 // HIGH = amplifier on

// --- microSD card (SD_MMC, 4-bit) ---
#define PIN_SD_CLK 16
#define PIN_SD_CMD 15
#define PIN_SD_D0 17
#define PIN_SD_D1 18
#define PIN_SD_D2 13
#define PIN_SD_D3 14
