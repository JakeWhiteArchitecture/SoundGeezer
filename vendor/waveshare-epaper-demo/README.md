# Waveshare e-paper demo code (reference copy)

This folder is **Waveshare's code, not ours**. It is a reference copy of their
examples for the **ESP32-S3-ePaper-1.54** board (the one with the 1.54 inch
black-and-white e-paper screen). Nothing in `firmware/` builds from it.

| | |
|---|---|
| Source | https://github.com/waveshareteam/ESP32-S3-ePaper-1.54 |
| Commit | `16ab0e8d8caece4b5e2dbc108aa8b9512952d422` (3 December 2026) |
| Waveshare's instructions | https://docs.waveshare.com/ESP32-S3-ePaper-1.54 |
| Licence | Waveshare's repository has **no licence file**. Some bundled parts carry their own (for example Espressif's `esp_codec_dev` is Apache-2.0). Fine as a private reference; check before publishing this repository |

The files are unchanged from Waveshare's repository. Only this README is ours.

## What is here (20MB)

| Folder | What it is |
|---|---|
| `examples/Arduino/` | All twelve Arduino examples: battery reading, clock chip, temperature sensor, SD card, Wi-Fi, power button, audio record and play, LVGL 8 and 9 on the e-paper, sleep and wake, touch |
| `examples/Arduino/Tools Configuration.png` | Screenshot of the Arduino IDE board settings |
| `examples/ESP-IDF/V2/11_FactoryProgram/` | Source code of the firmware the board ships with |
| `firmware-images/` | Ready-built factory firmware for both board versions, flashed at address `0x0`. Waveshare's own README in there says which file is for which version |
| `schematic/` | Circuit diagram. Waveshare's repository only has the one for the touch version of the board |
| `UPSTREAM_README.md` | Waveshare's own README from the top of their repository |

## What was left out, and why

The full download is 614MB. Most of it is public libraries and duplicates, and
putting it in git would make every clone of this repository slow for ever.

| Left out | Size | Where to get it |
|---|---|---|
| `01_Arduino_Libraries/` (lvgl 8, lvgl 9, SensorLib) | 367MB | Arduino Library Manager or PlatformIO |
| The other ESP-IDF examples | about 160MB | Waveshare's repository. They are the same examples as the Arduino ones, mostly bundled libraries. V1 and V2 differ only in settings files |
| `02_Example/XiaoZhi/` and the XiaoZhi firmware images (an AI chat assistant) | about 60MB | Waveshare's repository |
| Dimension drawings | 3MB | Waveshare's repository |

To get everything, exactly as Waveshare ships it:

```bash
git clone https://github.com/waveshareteam/ESP32-S3-ePaper-1.54
```

## There are two versions of this board

Waveshare says example programs are **not interchangeable** between them.

| | V1 | V2 (sold from November 2025) |
|---|---|---|
| How to tell | No mark | "V2" printed on the back or top-left of the circuit board |
| Chip | ESP32-S3FH4R2 | ESP32-S3-PICO-1-N8R8 |
| Flash / PSRAM | 4MB / 2MB | 8MB / 8MB |

## How this board differs from the LCD board

The firmware was first written for the ESP32-S3-**LCD**-1.54 and then moved
to this board. The table shows what changed, read from the demo code in this
folder. The full, current notes are in `docs/HARDWARE.md`. Nothing here has
been checked on a real board.

| | LCD board (old target) | E-paper board (what `firmware/` targets now) |
|---|---|---|
| Screen | 240×240 colour LCD, ST7789 | 200×200 black-and-white e-paper |
| Screen pins | MOSI 39, SCLK 38, CS 21, DC 45, RST 40, backlight 46 | MOSI 13, SCK 12, CS 11, DC 10, RST 9, BUSY 8, screen power 6 |
| Buttons | Three: BOOT 0, PWR 5, PLUS 4 | **Two**: BOOT 0, PWR 18 |
| Microphone | Two, through an ES7210 chip | One, through the ES8311 chip |
| Audio pins | MCLK 8, BCLK 9, WS 10, DIN 11, DOUT 12, amp 7 | MCLK 14, BCLK 15, WS 38, DIN 16, DOUT 45, amp 46, audio power 42 |
| I2C | SDA 42, SCL 41 | SDA 47, SCL 48 |
| SD card | 4 data wires: CLK 16, CMD 15, D0-D3 17/18/13/14 | 1 data wire: CLK 39, CMD 41, D0 40 |
| Stay-on pin (battery) | GPIO 2 | GPIO 17 |
| Battery voltage | GPIO 1 | GPIO 4 |
| Clock chip | None (time from the internet only) | PCF85063, keeps time through power-off, I2C address `0x51` |
| Extra sensor | Motion sensor (QMI8658) | Temperature and humidity (SHTC3), I2C address `0x70` |
| Flash / PSRAM | 16MB / 8MB | 4MB / 2MB (V1) or 8MB / 8MB (V2) |

Where each number came from: `examples/Arduino/07_BATT_PWR_Test/user_config.h`
(screen, buttons, power, I2C), `08_Audio_Test/src/codec_board/board_cfg.h`
(audio), `04_SD_Card/sdcard_bsp.cpp` (SD card), `01_ADC_Test/adc_bsp.cpp`
(battery, ADC1 channel 3).

## How the e-paper screen updates

From `examples/Arduino/07_BATT_PWR_Test/src/display/epaper_driver_bsp.cpp`.
The driver has two ways to update the screen:

- **Full refresh** (`EPD_Init` + `EPD_Display`): the whole screen flashes
  black and white, then shows a clean picture.
- **Partial refresh** (`EPD_Init_Partial` + `EPD_DisplayPart`): changes the
  picture without the flash. Faster, but leaves faint ghosts of old pictures
  that build up until the next full refresh.

Each pixel is black or white only. There is no grey and no backlight.

## Putting the factory firmware back on the board

This wipes whatever is on the board. Pick the file for your board version
(see `firmware-images/README.md`). Replace `PORT` and `FILE`.

```bash
pip install esptool
```

```bash
python -m esptool --chip esp32s3 --port PORT write-flash 0x0 firmware-images/FILE
```

If the board does not respond, hold the BOOT button while plugging in the USB
cable, then try again.
