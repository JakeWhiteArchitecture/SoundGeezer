# Hardware notes: Waveshare ESP32-S3-LCD-1.54

Everything in the tables below was read from Waveshare's own demo code, not
measured on a board. Source: https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54
(folder `examples/ESP32-S3-LCD-1.54-demo`, the non-touch version). The file each
fact came from is given so it can be re-checked. The same numbers are in
`firmware/include/pins.h`.

**This page is about the LCD board.** The e-paper board
(ESP32-S3-ePaper-1.54) has different pins, two buttons instead of three, one
microphone and a real clock chip. See the comparison table in
[`vendor/waveshare-epaper-demo/README.md`](../vendor/waveshare-epaper-demo/README.md).

**Still to confirm on the real board** is listed at the bottom.

## Chip and build settings

From `Arduino-3.2.0/ESP32-S3-LCD-1.54-Arduino-Setting.png`:

| Setting | Value |
|---|---|
| Board | ESP32S3 Dev Module |
| Arduino core | 3.2.0 (the demos are written for this) |
| USB CDC On Boot | Enabled |
| USB Mode | Hardware CDC and JTAG |
| Flash | 16MB, QIO 80MHz |
| PSRAM | OPI PSRAM (8MB) |
| Upload | UART0 / Hardware CDC, 921600 |

The USB-C port is the ESP32-S3's built-in USB. There is no USB-to-serial chip.
USB ID `303a:1001`. See [USB_VIRTUALBOX.md](USB_VIRTUALBOX.md).

## Pins

| Function | GPIO | Source file |
|---|---|---|
| **Buttons** (pressed = low) | | |
| BOOT (left) | 0 | `ESP-IDF-5.5.1/02_button_example/main/main.c` |
| PWR (middle) | 5 | same |
| PLUS (right) | 4 | same |
| **Power** | | |
| Battery power hold (high = stay on) | 2 | `01_factory/components/esp_bsp/bsp_power_manager.c` |
| Charging detect (low = charging) | 3 | same |
| Battery voltage (ADC, reading × 3) | 1 | same |
| **Display** ST7789 240×240, SPI | | |
| MOSI | 39 | `Arduino-3.2.0/examples/04_gfx_helloworld` |
| SCLK | 38 | same |
| CS | 21 | same |
| DC | 45 | same |
| RST | 40 | same |
| Backlight (high = on) | 46 | same |
| **I2C** (codecs and IMU) | | |
| SDA | 42 | `Arduino-3.2.0/examples/10_esp_sr` |
| SCL | 41 | same |
| **I2S audio** (shared by mic ADC and speaker DAC) | | |
| MCLK | 8 | `10_esp_sr`, `01_i2s_audio` |
| BCLK | 9 | same |
| WS / LRCK | 10 | same |
| DIN (from ES7210 mics) | 11 | `10_esp_sr` |
| DOUT (to ES8311 speaker DAC) | 12 | `01_i2s_audio` |
| Speaker amplifier enable (high = on) | 7 | `01_i2s_audio` |
| **microSD**, SD_MMC 4-bit | | |
| CLK | 16 | `Arduino-3.2.0/examples/07_sd_card_test` |
| CMD | 15 | same |
| D0 / D1 / D2 / D3 | 17 / 18 / 13 / 14 | same |

I2C addresses: ES7210 (microphones) `0x40`, ES8311 (speaker) `0x18`.

## The power button and battery

The factory firmware drives GPIO 2 high at start-up and drives it low when PWR
is long-pressed. So on battery:

- Pressing PWR switches the board on. The firmware must set GPIO 2 high
  straight away or the board switches off again when the button is released.
- Setting GPIO 2 low is "power off".
- **Deep sleep:** GPIO 2 has to be held high through deep sleep
  (`gpio_hold_en` + `gpio_deep_sleep_hold_en`), or the board will cut its own
  power and the timed wake for the 12:00 / 00:00 sync will never happen.
- GPIO 0, 4 and 5 are all RTC-capable, so all three buttons can wake the chip
  from deep sleep.

Battery level in the factory firmware: voltage = ADC millivolts × 3, then
below 3.52V = 1%, 3.64V = 20%, 3.76V = 40%, 3.88V = 60%, 4.0V = 80%, else 100%.

## Microphones

The ES7210 is set up in the demo for 16kHz, 16-bit, standard I2S, MCLK = 256 ×
sample rate, 30dB mic gain, mic bias 2.87V, and read as stereo (two mics). That
is exactly the format SoundGeezer wants before averaging to mono. The driver
files `es7210.cpp/.h` in the demo are Espressif's (Apache-2.0) and are copied
into `firmware/lib/es7210/`.

## What the schematic adds

Waveshare's schematic for the non-touch board
(https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-1.54/ESP32-S3-LCD-1.54-Schematic.pdf)
confirms the power pins above and adds:

- **Indicator light: the schematic is incomplete.** It shows no power or
  charging LED, and Waveshare's instruction pages do not mention one. But the
  real board has a small LED beside the USB-C socket (seen on Jake's board,
  flashing yellow and red on USB power with no battery connected). The likely
  cause is the charger chip (ETA6098) starting and stopping a charge because
  there is no battery; that is typical charger behaviour, not something
  Waveshare documents. Expect it to settle once a battery is plugged in.
  With no battery, `CHG_STAT` (GPIO 3) and the battery voltage reading are
  not meaningful.
- **No RTC chip.** Nothing but the ESP32-S3's own internal RTC, so the
  requirements' assumption (clock from NTP) is right. The "RTC" in the demo
  repo's README is not a separate chip.
- **Battery divider** is 200K over 100K, which is where the "reading x 3"
  comes from.
- **PWR button** (`KEY_PWR`, GPIO 5) also switches the battery supply on
  directly while held; `BAT_EN` (GPIO 2) then keeps it on through a transistor.
  On USB power the board is powered regardless of GPIO 2.

Waveshare's notes on its factory firmware: on battery, long-press the middle
button to power on, and long-press again and release to power off;
double-click the middle button to turn the screen off and on. Its first page
cycles the whole screen through red, green and blue.

## Still to confirm on the real board

1. **Which physical button is which.** The demo calls GPIO 5 the middle "PWR"
   button and GPIO 4 the right "PLUS" button. Check with the firmware's
   self-test screen (it shows each button as it is pressed).
2. **Does GPIO 5 read the PWR button while running on battery**, and does the
   board power on from USB without pressing PWR?
3. **Deep sleep on battery** with GPIO 2 held: does the board stay on and wake
   on the timer?
4. **SD card detect.** No card-detect pin is used in the demos, so "no card"
   is detected by the mount failing.
5. **Speaker volume** that is comfortable for the beeps and the reminder
   chirrup.
