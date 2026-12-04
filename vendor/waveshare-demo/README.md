# Waveshare demo code (reference copy)

This folder is **Waveshare's code, not ours**. It is here for reference: it is
where the pin numbers in `docs/HARDWARE.md` came from, and it gives known-good
examples to fall back on if SoundGeezer's own firmware misbehaves on the board.
Nothing in `firmware/` builds from this folder.

| | |
|---|---|
| Source | https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54 |
| Commit | `cf676aa6351b7580c79f6d50a1a296a68e149273` (18 November 2026) |
| Licence | Apache-2.0, see [LICENSE](LICENSE) |
| Board | ESP32-S3-LCD-1.54, the **non-touch** version |

The files are unchanged from Waveshare's repository. Only this README is ours.

## What is here

| Folder | What it is |
|---|---|
| `examples/ESP32-S3-LCD-1.54-demo/Arduino-3.2.0/examples/` | The ten Arduino example sketches: audio, buttons, IMU, screen, Wi-Fi scan, fonts, SD card, LVGL 8 and 9, speech recognition |
| `examples/ESP32-S3-LCD-1.54-demo/Arduino-3.2.0/ESP32-S3-LCD-1.54-Arduino-Setting.png` | Screenshot of the Arduino IDE board settings |
| `examples/ESP32-S3-LCD-1.54-demo/ESP-IDF-5.5.1/` | The five ESP-IDF examples, including `01_factory` (the firmware the board ships with) |
| `firmware-images/ESP32-S3-LCD-1.54_FactoryOnly_20260319.bin` | Ready-built factory firmware, one file, flashed at address `0x0` |
| `firmware-images/examples/` | Ready-built versions of the five ESP-IDF examples |
| `schematic/ESP32-S3-LCD-1.54-Schematic.pdf` | The circuit diagram, from https://files.waveshare.com/wiki/ESP32-S3-Touch-LCD-1.54/ESP32-S3-LCD-1.54-Schematic.pdf |
| `UPSTREAM_README.md` | Waveshare's own README from the top of their repository |

## What was left out, and why

The full download is about 570MB. Almost all of that is things that are easy
to get elsewhere, and putting them in git would make every clone of this
repository slow for ever. This copy is 6.5MB.

| Left out | Size | Where to get it |
|---|---|---|
| `Arduino-3.2.0/libraries/` (bundled copies of public libraries) | 236MB | Arduino Library Manager or PlatformIO: GFX Library for Arduino 1.6.0, lvgl 8.3.11, U8g2 2.35.30, SensorLib 0.2.6, OneButton 2.6.1, ESP32-audioI2S, arduinoVNC |
| `01_i2s_audio/data/1.mp3` (a sample music track) | 9.8MB | Waveshare's repository. Any MP3 named `1.mp3` works with that example |
| The touch-screen board's demo and firmware | about 300MB | Waveshare's repository. Wrong board for us |
| Photos used in Waveshare's README | small | Waveshare's repository |

To get everything, exactly as Waveshare ships it:

```bash
git clone https://github.com/waveshareteam/ESP32-S3-Touch-LCD-1.54
```

## Putting the factory firmware back on the board

Useful as a "is the board itself all right?" test. This wipes whatever is on
the board. Replace `PORT` with the board's port (`/dev/ttyACM0` on Linux, a
`COM` number on Windows).

```bash
pip install esptool
```

```bash
python -m esptool --chip esp32s3 --port PORT erase-flash
```

```bash
python -m esptool --chip esp32s3 --port PORT write-flash 0x0 firmware-images/ESP32-S3-LCD-1.54_FactoryOnly_20260319.bin
```

Run the last command from inside this folder. If the board does not respond,
hold the BOOT (left) button while plugging in the USB cable, then try again.

`firmware-images/README.md` is Waveshare's own note about these files. It also
mentions the touch-screen image, which is not copied here.
