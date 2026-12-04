# SoundGeezer firmware

For the Waveshare ESP32-S3-LCD-1.54. PlatformIO project, Arduino core 3.2.0.

## Where this stands

**This firmware has never been compiled for the ESP32 or run on a board.** It
was written on a machine with no board attached and no access to the ESP32
compiler. What has been done:

- The hardware-free logic in `lib/sg_core/` is tested (23 tests, all pass).
- Every file in `src/` passes a syntax check against stand-in headers, and
  each library call was checked by hand against the Arduino core 3.2.0 source.
- Pin numbers and codec settings come from Waveshare's demo code
  ([docs/HARDWARE.md](../docs/HARDWARE.md)).

So expect the first real build to need a few fixes, and treat everything that
touches hardware as unproven until the checklist below has been worked through.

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

After the first flash, updates can go over Wi-Fi. Press PWR to sync; the device
then stays on Wi-Fi for `ota_window_s` seconds. During that time run:

```bash
SG_OTA_PASSWORD=your-ota-password pio run -e soundgeezer_ota -t upload
```

## Bring-up checklist

Work through these in order with no SD card fitted. The device starts in a
self-test screen when there is no card.

| # | Check | Expect |
|---|---|---|
| 1 | Plug in USB, open the serial monitor | A line starting `boot 1, settings from ...` |
| 2 | Screen | "no card" in amber, with three button names underneath |
| 3 | Press each button | Its name changes to capitals in brackets. **Confirm which physical button is BOOT, PWR and PLUS** and swap the numbers in `include/pins.h` if they differ |
| 4 | Speak | The bar under the text moves. If it says "audio chip error", the ES7210 or ES8311 did not answer on I2C |
| 5 | Press PLUS | A low "no" tone from the speaker (cannot record without a card) |
| 6 | Press PWR (with `secrets.h` filled in) | "syncing", then "all synced / 0 confirmed" and a rising tone. The status line now shows the time |
| 7 | Within the update window, send an OTA update | Screen shows "updating N%", device restarts |
| 8 | Long-press PWR | "goodbye". On battery the board switches off; on USB it sleeps until a button is pressed |
| 9 | Unplug USB with the battery connected | Stays on (the power latch on GPIO 2 is working) |

Then with a card (FAT32, with `/config.json`, see `sd_card/`):

| # | Check | Expect |
|---|---|---|
| 10 | Start | Idle screen, folders `/recording`, `/outbox`, `/trash` created |
| 11 | Hold PLUS for 3 seconds, speak, release | Beep, "to-do" timer, double beep, "saved". A `TODO_...wav` in `/outbox/` that plays on a computer |
| 12 | Tap PLUS briefly | "too short", nothing new on the card |
| 13 | Press BOOT, talk, press BOOT | A `MEET_...wav` in `/outbox/` |
| 14 | Press PWR with the server running | "2 of 2", "all synced", files now in `/trash/` with a number in front, and in the server's `inbox/` |
| 15 | Pull the power during a long recording, restart | Log says "recovered ... after an unclean stop"; the file is in `/outbox/` and plays |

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
  audio_io            microphones in, beeps and chirrup out
  server_sync         Wi-Fi, clock, upload with hash check, fetch reminders
  reminder_store      deadline reminders kept between syncs
  ota                 over-the-air update window
  screen              plain-text screens now; the faces go here in phase 2
  buttons, power, timekeeper
lib/
  sg_core/            hardware-free logic and the safety rules (tested)
  es7210/, es8311/    codec drivers from Waveshare's demo (Apache-2.0)
test/test_core/       tests for sg_core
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
| Sync on PWR press, hash confirmation, trash, 24-hour purge | Written |
| Hard rules in 6.4 | Written, and the rules themselves are tested |
| OTA updates | Written |
| No-card start-up and self-test (5.5) | Written |
| Deadline chirrup (6.6) | Written. Shows as text; the reminder face is phase 2 |
| Beeps | Written |
| Scheduled sync with deep sleep and retries | Written but switched off. Build with `-DSG_DEEP_SLEEP=1` once deep sleep on battery has been proven (docs/HARDWARE.md) |
| Faces, blink, pencil wiggle (section 7) | Not started. `screen.cpp` shows text for now |
