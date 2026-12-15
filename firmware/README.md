# SoundGeezer firmware

For the Waveshare ESP32-S3-ePaper-1.54, hardware version **V2** ("V2" is
printed on the back of the board). PlatformIO project, Arduino core 3.2.0.

## Where this stands

**This firmware has never been compiled for the ESP32 or run on a board.** It
was written on a machine with no board attached and no access to the ESP32
compiler. What has been done:

- The hardware-free logic in `lib/sg_core/` is tested (29 tests, all pass).
- The screens have been drawn on a computer by the firmware's own drawing
  code: [docs/screens/screens.png](../docs/screens/screens.png).
- Every file in `src/` passes a syntax check against stand-in headers, and
  each library call was checked by hand against the Arduino core 3.2.0 source.
- Pin numbers, the e-paper command sequence and the sound chip settings come
  from Waveshare's demo code and schematic
  ([docs/HARDWARE.md](../docs/HARDWARE.md)).

So expect the first real build to need a few fixes, and treat everything that
touches hardware as unproven until the checklist below has been worked through.

## The buttons

| Button | Action | Result |
|---|---|---|
| BOOT | Hold | Record a to-do while held |
| PWR | Click | Start a long recording. Click again to stop |
| PWR | Double click | Sync now |
| PWR | Hold 1.5 seconds | Power off |

The green light is on while it is recording.

## First build (on the machine with the board)

1. Install PlatformIO: `pip install platformio`
2. Optional, for use with no SD card: copy `include/secrets.example.h` to
   `include/secrets.h` and put in your Wi-Fi and server details.
3. Build:

   ```bash
   cd firmware && pio run -e soundgeezer
   ```

4. Flash over USB (hold BOOT while plugging in if it will not connect):

   ```bash
   pio run -e soundgeezer -t upload
   ```

5. Watch the log:

   ```bash
   pio device monitor
   ```

Board not showing up inside a VM? See
[docs/USB_VIRTUALBOX.md](../docs/USB_VIRTUALBOX.md).

After the first flash, updates can go over Wi-Fi. Double-click PWR to sync;
the device then stays on Wi-Fi for `ota_window_s` seconds. During that time
run:

```bash
SG_OTA_PASSWORD=your-ota-password pio run -e soundgeezer_ota -t upload
```

Flashing replaces Waveshare's factory firmware. To put that back, see
[vendor/waveshare-epaper-demo/README.md](../vendor/waveshare-epaper-demo/README.md).

## Bring-up checklist

Work through these in order with no SD card fitted. The device starts in a
self-test screen when there is no card.

| # | Check | Expect |
|---|---|---|
| 1 | Plug in USB, open the serial monitor | A line starting `boot 1, settings from ...`. It also says whether the sound chip answered and where the time came from |
| 2 | Screen | Flashes black and white once, then a face with "no card". If the log says "no answer from the e-paper panel", check the screen pins and the screen supply (GPIO 6) in `include/pins.h`. If the picture is sideways or upside down, change `kRotation` in `src/screen.cpp` |
| 3 | Press each button | Its name goes into capitals and brackets within a second: `[BOOT]`, `[PWR]`. If they are the wrong way round, swap the two numbers in `include/pins.h` |
| 4 | Speak | The bar under the text moves. If it never moves, try `kMicChannel = 1` in `src/audio_io.cpp`. If it is always full or always tiny, change `kMicGain` there. "sound chip error" means the ES8311 did not answer on I2C |
| 5 | Press BOOT | A low "no" tone from the speaker (cannot record without a card) |
| 6 | Double-click PWR (with `secrets.h` filled in) | "syncing", then "all synced / 0 confirmed" and a rising tone. The status line now shows the time |
| 7 | Within the update window, send an OTA update | Screen shows "new firmware", device restarts |
| 8 | Unplug USB and the battery for a minute, reconnect | Log says `clock not set`. After the next sync, restart: log says `clock from clock chip` |
| 9 | Hold PWR | The screen flashes and shows the "off" face. On battery the board switches off when you let go; on USB it sleeps until a button is pressed |
| 10 | Unplug USB with the battery connected | Stays on (the power latch on GPIO 17 is working) |

Then with a card (FAT32, with `/config.json`, see `sd_card/`):

**If the screen still says there is no card:**

| Screen says | Meaning | Fix |
|---|---|---|
| "card not FAT32" | A card is in and answering, but it cannot be read. Nearly always the card is formatted exFAT, which is how cards of 64GB and up are sold | Re-format it as FAT32 on a computer (this wipes the card). Windows will not offer FAT32 for cards over 32GB; on Linux use the command below, or use a 32GB or smaller card |
| "no card" | Nothing answers at all | Push the card in until it clicks, try another card, then check the three SD pins in `include/pins.h` |

A card can be pushed in while the device is on; it is found within a few
seconds. The same reason is printed on the serial port at start-up.

Formatting on Linux. **Check the device name first** with `lsblk`: the wrong
name wipes the wrong disk. Replace `sdX1` with the card's partition.

```bash
sudo mkfs.vfat -F 32 /dev/sdX1
```

| # | Check | Expect |
|---|---|---|
| 11 | Start | Idle face, folders `/recording`, `/outbox`, `/trash` created |
| 12 | Hold BOOT for 3 seconds, speak, release | Beep, green light on, "listening", double beep, "saved". A `TODO_...wav` in `/outbox/` that plays on a computer |
| 13 | Tap BOOT briefly | "too short", nothing new on the card |
| 14 | Click PWR, talk, click PWR | Green light on, "recording". A `MEET_...wav` in `/outbox/` |
| 15 | Double-click PWR with the server running | "2 of 2", "all synced", files now in `/trash/` with a number in front, and in the server's `inbox/` |
| 16 | Pull the power during a long recording, restart | Log says "recovered ... after an unclean stop"; the file is in `/outbox/` and plays |

Things to judge by eye and ear once it runs: how ghosty the screen gets
between clean redraws (`kPartialsBeforeClean` in `src/screen.cpp`), the
speaker volume (`kSpeakerVolume` in `src/audio_io.cpp`), and whether a
recording made across a room is loud enough (`kMicGain`).

## Seeing the screens without a board

```bash
sh firmware/preview_screens.sh
```

This runs `src/screen_draw.cpp` on your computer and writes
`docs/screens/screens.png`. It needs g++, Python with Pillow, and the Adafruit
GFX library, which PlatformIO downloads the first time you build. Change a
face, run it, look at the picture.

## Layout

```
platformio.ini        build settings (board, libraries, OTA)
include/pins.h        every GPIO number, in one place
include/secrets.example.h   fallback Wi-Fi / server settings for no-card use
sd_card/              example config.json for the card
src/
  main.cpp            the main program: what each button does, which screen shows
  settings            reads config.json (card -> saved copy -> built-in fallback)
  storage             SD card folders, outbox, trash. The only code that deletes
  recorder            writes WAV files, crash-safe
  audio_io            microphone in, beeps and chirrup out
  server_sync         Wi-Fi, clock, upload with hash check, fetch reminders
  reminder_store      deadline reminders kept between syncs
  ota                 over-the-air update window
  screen              the screen's background task: what to show, and when to redraw
  screen_draw         the faces and text (pure drawing, also runs on a computer)
  epd_panel           sends a finished picture to the e-paper glass
  timekeeper, rtc_chip   the clock, and the chip that keeps it through power-off
  buttons, power
lib/
  sg_core/            hardware-free logic and the safety rules (tested)
  es8311/             sound chip driver from Waveshare's demos (Apache-2.0)
test/test_core/       tests for sg_core
test/preview/         draws the screens on a computer
```

## Tests

With PlatformIO:

```bash
cd firmware && pio test -e native
```

Or with nothing but g++:

```bash
sh firmware/run_core_tests.sh
```

## What is and is not built

| Requirement | State |
|---|---|
| To-do and long recording to SD, crash recovery | Written |
| Sync on PWR double click, hash confirmation, trash, 24-hour purge | Written |
| Hard rules in 6.4 | Written, and the rules themselves are tested |
| OTA updates | Written |
| No-card start-up and self-test (5.5) | Written |
| Clock chip (6.5) | Written. The date arithmetic is tested |
| Deadline chirrup (6.6) | Written, with a reminder face |
| Faces on the e-paper (section 7) | Written: ten simple faces. No animation; e-paper is too slow for it |
| Beeps, green recording light | Written |
| Scheduled sync with deep sleep and retries | Written but switched off. Build with `-DSG_DEEP_SLEEP=1` once deep sleep on battery has been proven (docs/HARDWARE.md) |
