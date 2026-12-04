# SoundGeezer: requirements

A pocket voice recorder for to-do notes and meeting recordings. It records to an SD card, syncs to a home server twice a day, and the server turns each recording into a markdown file in a `tasks` folder.

Based on the "private AI note taker" idea (ESP32 recorder plus local AI server), extended for offline use on site.

> **Changes from the original "SoundBoy" requirements**
>
> - Renamed to SoundGeezer throughout (project, `source:` value, example URLs, Syncthing folder name). File name prefixes `TODO_`, `MEET_`, `NOTE_` are unchanged.
> - **New: deadline chirrup and reminder** (6.6, 8.9, a new face row in 7, acceptance tests 19 to 22).
> - **New: running with no SD card** (5.5, acceptance test 23).
> - Section 2 updated with what Waveshare's demo code shows: pins are known, PWR is a power latch, and the board may have an RTC chip. Details in [HARDWARE.md](HARDWARE.md).
> - Small clarifications marked *(clarified)* where the original left a gap.

---

## 1. Scope

This repo contains two parts:

| Part | Runs on | Job |
|---|---|---|
| `firmware/` | Waveshare ESP32-S3-LCD-1.54 | Record, store, show face, sync, verify, trash, purge, chirrup |
| `server/` | Home server (Jetson Orin Nano Super) | Receive, verify, transcribe, write markdown to `tasks/` |
| Tron integration | Jetson, inside Tron | Meeting minutes review: ask Jake the checkpoint questions, then finalise |

Out of scope: anything that reads or acts on the `tasks/` folder. That is a separate repo.

---

## 2. Hardware

**Board:** Waveshare ESP32-S3-LCD-1.54 (non-touch, with 3.7V lithium battery)

- ESP32-S3R8, dual-core LX7 at 240MHz, 8MB PSRAM, 16MB flash
- 1.54" IPS LCD, 240×240, ST7789 driver, SPI
- ES7210 ADC with dual microphones (echo cancellation capable)
- ES8311 codec, NS4150B amplifier, onboard speaker
- QMI8658 6-axis IMU
- TF (microSD) card slot, use 32GB FAT32
- Three buttons: BOOT, PWR, PLUS
- MX1.25 lithium battery header with charge management
- Wi-Fi 2.4GHz, BLE 5

**Pins, buttons and power latch:** taken from the Waveshare demo code and written up in [HARDWARE.md](HARDWARE.md). The PWR button **is** tied to power-latch circuitry: the firmware holds GPIO 2 high to stay on and drops it to power off. Docs: https://docs.waveshare.com/ESP32-S3-Touch-LCD-1.54 (same board, the touch is the only difference).

**RTC chip: unconfirmed.** The original assumption stands: the clock is set by NTP at each sync and kept by the ESP32's internal RTC through deep sleep. If the battery goes flat, the clock is invalid until the next successful sync (see 6.4). Waveshare's repo README mentions an RTC, but no demo uses one; if an I2C scan finds one, it can be added later to survive a flat battery.

---

## 3. Firmware stack

- PlatformIO, Arduino framework on ESP-IDF (ESP32-S3), Arduino core 3.x
- Display: Arduino_GFX (`GFX Library for Arduino`), because that is what Waveshare's demos for this board use and its pin setup is known to work. Faces are drawn from primitives, no bitmaps. *(Changed from LovyanGFX / TFT_eSPI.)*
- Audio: ES7210 over I2S using the driver from the Waveshare demo
- SD: SD_MMC, 4-bit
- HTTPS: `HTTPClient` + `WiFiClientSecure`, with the server's root CA embedded (or in `/ca.pem` on the SD card)

---

## 4. Configuration

All settings live in `/config.json` on the SD card so changes need no reflash.

```json
{
  "wifi": [
    {"ssid": "Office", "password": "..."},
    {"ssid": "Home", "password": "..."},
    {"ssid": "Jake's phone", "password": "..."}
  ],
  "server_url": "https://soundgeezer.example.com/upload",
  "lan_server_url": "http://192.168.1.50:8765/upload",
  "token": "long-random-string",
  "timezone": "GMT0BST,M3.5.0/1,M10.5.0",
  "sync_times": ["12:00", "00:00"],
  "retry_interval_min": 30,
  "retry_window_min": 120,
  "trash_hours": 24,
  "quiet_hours": ["22:00", "07:00"],
  "ota_password": "another-random-string",
  "ota_window_s": 120
}
```

- Try `lan_server_url` first, fall back to `server_url`.
- Timezone is UK local time with daylight saving.
- `quiet_hours`: no reminder chirrups between these times (6.6).
- `ota_password`, `ota_window_s`: after a manual sync the device stays on Wi-Fi this long so new firmware can be sent over the air. Leave the password out to switch OTA off.
- *(clarified)* If there is no SD card, the firmware uses the last good config it saw (kept in flash), or failing that a built-in fallback (`firmware/include/secrets.h`). See 5.5.

---

## 5. Recording

### 5.1 Buttons

| Button | Action | Result |
|---|---|---|
| PLUS | Press and hold | Record a to-do note while held. Release to stop. |
| BOOT | Single press | Start a long recording (meeting or personal note). Press again to stop. |
| PWR | Short press | Sync now |
| PWR | Long press | Power off |

If button wiring forces a different mapping, keep the behaviours and remap the buttons.

- Any button press wakes the device from deep sleep.
- To-do notes shorter than 1 second are discarded (accidental taps). *(clarified)* The file is not created on the card until 1 second of audio has been captured, so discarding never deletes anything.
- A to-do press during a meeting recording is ignored.
- Any button press also silences a reminder chirrup (6.6).

### 5.2 Audio format

- WAV, 16kHz, 16-bit, mono (average the two mic channels)
- About 115MB per hour; a 32GB card holds over 250 hours
- Write in chunks from a PSRAM ring buffer so SD write stalls do not drop audio

### 5.3 File naming and folders

```
/recording/   file currently being written
/outbox/      finished, not yet confirmed by the server
/trash/       confirmed by the server, waiting 24 hours for deletion
/config.json
/reminders.json   open to-dos with a deadline, from the last sync (6.6)
/log.txt
```

File names: `TODO_YYYYMMDD_HHMMSS.wav` and `MEET_YYYYMMDD_HHMMSS.wav`

If the clock is invalid, use `TODO_NOCLOCK_<boot-count>_<millis>.wav`. The server records its received time instead. *(clarified)* The boot count is kept in flash, not RTC memory, so it keeps counting after a flat battery and names cannot repeat.

### 5.4 Crash safety

- Record into `/recording/`. On stop, finalise the WAV header and move the file to `/outbox/`.
- Update the WAV header size fields every 10 seconds during long recordings.
- On boot, any file left in `/recording/` is repaired (header sizes fixed from file length) and moved to `/outbox/`.

### 5.5 No SD card *(new)*

The device must start and be useful for testing with no card fitted.

- Show a "no card" screen instead of the idle face. Recording is refused with the error beep.
- Wi-Fi, time sync, over-the-air updates and the reminder list still work, using the config described in section 4.
- A self-test screen shows: each button as it is pressed, a live microphone level bar, battery, Wi-Fi and card state. This is how the board is checked before a card arrives.
- When a card is fitted, the folders in 5.3 are created on the next start.

---

## 6. Sync

### 6.1 Schedule

- Scheduled sync at 12:00 and 00:00 local time.
- Before deep sleep, calculate seconds until the next sync time and set a timer wakeup. *(clarified)* If a reminder deadline (6.6) comes sooner, wake for that instead.
- If no known Wi-Fi is found or the server cannot be reached, retry every 30 minutes for up to 2 hours, then wait for the next scheduled time.
- PWR short press triggers an immediate sync at any time.

### 6.2 Upload and confirm

For each file in `/outbox/`, oldest first:

1. Calculate the SHA-256 of the file on the device.
2. POST the file to the server with headers:
   - `Authorization: Bearer <token>`
   - `X-Filename: <name>`
   - `X-SHA256: <hash>`
   - `X-Recorded-Type: todo` or `meeting`
3. The server returns `{"status": "stored", "sha256": "<server hash>"}`.
4. **Only if the server hash exactly matches the device hash** is the upload counted as confirmed.
5. Confirmed: rename and move to `/trash/<unix-time-moved>__<original-name>`.
6. Not confirmed (any error, timeout, mismatch): leave in `/outbox/`, log it, continue with the next file.

Uploads must stream from SD in chunks; never load a whole file into RAM.

After the uploads, fetch the reminder list (6.6).

### 6.3 Trash and purge

- On every wake (scheduled or button), delete any file in `/trash/` whose embedded move time is 24 hours old or more.
- The move time is stored in the file name, so no separate index is needed.

### 6.4 Hard rules

- **No file outside `/trash/` is ever deleted by the firmware.**
- **No file enters `/trash/` without a matching server hash.**
- If the clock is invalid (not set since power loss), skip purging entirely.
- If the SD card fills up: purge `/trash/` early (oldest first). If still full, stop recording, show the card-full face and never delete from `/outbox/`.

### 6.5 Time

- At every successful Wi-Fi connection, set the clock from NTP (`pool.ntp.org`).
- Mark the clock as valid in RTC memory after NTP succeeds.

### 6.6 Deadline chirrup and reminder *(new)*

If a to-do with a deadline has not been completed or removed by its deadline, SoundGeezer chirrups and shows a reminder.

- At each sync the device asks the server `GET /reminders` and saves the answer as `/reminders.json`. It lists every open to-do that has a `due:` date (8.9).
- The device wakes when a deadline passes (timer wake, like a scheduled sync but with no Wi-Fi needed).
- On that wake, and on every later wake while the task is still on the list: play the chirrup and show the reminder face with the task title, project and how overdue it is.
- The chirrup plays **once per task**. After that the reminder stays on screen (and in the status line as "1 overdue") on every wake until the task leaves the list, with no more sound.
- Any button press silences the chirrup and dismisses the reminder screen for that wake.
- No chirrups during `quiet_hours` (default 22:00 to 07:00). A deadline that passes in quiet hours chirrups at the end of them.
- If the clock is invalid, no chirrups (the device cannot know what is overdue).
- A to-do with only a due **date** counts as overdue at 17:00 that day (server setting `DUE_TIME_DEFAULT`). The CalDAV phone alarm (8.7) is still at 09:00 that morning, so the phone is the heads-up and the chirrup is the "you missed it".
- The device only learns that a task was completed at its next sync, so a task finished at 16:00 can still chirrup at 17:00. Pressing PWR (sync now) after ticking things off avoids that.

**Open questions for Jake:**

1. How is a task marked complete? The server treats a to-do as open while its file is still in the server's `tasks/` folder and its front matter does not say `status: done` (or `done: true`). But Syncthing is send-only (8.8), so deleting or moving a file on the daily driver does not remove it on the Jetson. Either the tasks repo writes `status: done` back, or the share becomes two-way, or Tron marks things done.
2. Should the chirrup repeat (for example once a day) until the task is done, rather than once only?
3. Is 17:00 the right time for date-only deadlines?

---

## 7. Display and face

240×240 screen, dark background, teal face (`#5DCAA5`, highlights `#9FE1CB`). The face is drawn from rounded rectangles, arcs and circles.

| State | Face | Extras |
|---|---|---|
| Asleep / idle | Closed curved eyes, small flat mouth | Small "z z" |
| To-do listening | Tall open eyes, small round "o" mouth | Sound-wave arcs either side, label "to-do" |
| Long recording (meeting or note) | Eyes glancing down, content small smile | Notepad with lines and an amber pencil bottom right, red record dot top left, elapsed timer |
| Syncing | Eyes looking up | Upload arrow, "3 of 5" progress |
| All synced | Happy arc eyes, big smile | Green tick, "5 confirmed" |
| Card full / error | Amber worried eyes with brows raised at the middle | Wobbly mouth, "sync needed" |
| Reminder *(new)* | Wide eyes, open "o" mouth, one eyebrow raised | Amber bell top right, task title, "due 2h ago" |
| No card *(new)* | Amber worried eyes | Card outline with a cross, "no card" |

Animation:
- Blink every 3 to 6 seconds (random) when awake.
- During meeting recording the pencil wiggles gently.
- After a sync, show the result face for 5 seconds before sleeping.
- During long meeting recordings, turn the backlight off after 15 seconds; any button tap shows the face and timer for 5 seconds.
- A reminder stays on screen for 15 seconds, or until a button is pressed.

Status line (small text at the bottom when not recording): battery %, files waiting in `/outbox/`, time, and "N overdue" if any.

Speaker: short beep on record start, double beep on stop, rising tone on sync success, low tone on failure, and a **chirrup** (two quick rising trills) for a missed deadline. Keep volume moderate on battery.

---

## 8. Server

### 8.1 Stack

- Python 3, FastAPI, Uvicorn
- Runs on the Jetson as a systemd service
- Reachable on the LAN, and from the internet through the existing reverse proxy or tunnel over HTTPS

### 8.2 Upload endpoint

`POST /upload`

1. Reject if the bearer token is wrong (401).
2. Stream the body to `inbox/.partial/<name>`.
3. Calculate SHA-256 while streaming.
4. `fsync`, then move to `inbox/<name>`.
5. Return `{"status": "stored", "sha256": "<hash>"}`.
6. If a file with the same name and hash already exists, return the same response (idempotent, so a retried upload is safe).
7. If the client hash differs from the server hash, delete the partial and return 422 with both hashes.
8. *(clarified)* If a file with the same name but a **different** hash was already accepted, keep the first one, store nothing, and return 409. The device leaves its file in `/outbox/`.
9. *(clarified)* File names that do not match the patterns in 5.3 are refused with 400.

**Optional, config flag `CONFIRM_AFTER_TRANSCRIBE`:** when on, only return `stored` after transcription succeeds. Default off for v1.

### 8.3 Processing

A worker watches `inbox/` and processes each new file:

**To-do files (`TODO_*`)**
1. Transcribe with Parakeet (same engine as PyKeeta).
2. Send the transcript to the local LLM to produce a clean task title, plus project and due date if spoken.
3. Write a markdown file to `tasks/`.

**Long recordings (`MEET_*`): meeting or personal note?**

The BOOT button makes a long recording. It is not always a meeting: often it is Jake talking through a personal note, a brain dump or a list of things to do. The server decides which it is after transcription:

1. Transcribe with Parakeet.
2. Speaker diarisation (pyannote or similar, running locally).
3. Classify:
   - **Spoken intro says what it is** (overrides everything): an intro starting "Meeting" or "Site meeting" means a meeting; "Note", "Notes" or "To-dos" means a personal note.
   - **No intro:** one speaker means a personal note; two or more speakers means a meeting.
   - Record the result and the reason in the front matter (`classified_by: intro` or `classified_by: speakers`).

**If it is a meeting:**
4. Tron drafts the minutes and flags merge candidates, then asks Jake the checkpoint questions (see 8.6).
5. Only after Jake has answered, write the final minutes to `tasks/`.

**If it is a personal note:**
4. The local LLM extracts every separate task in the note, each with a clean title, plus project and due date if spoken.
5. Write one to-do markdown file per task to `tasks/`, in the same format as a `TODO_*` file, with `from_note:` pointing to the note. *(clarified)* These are named `TODO_<timestamp>_01.md`, `_02.md` and so on.
6. Write the note itself to `tasks/` as `NOTE_<timestamp>.md`: a short tidy summary, the list of tasks extracted (linked to their files), and the full transcript.
7. No review checkpoints: personal notes are processed automatically, like to-dos.
8. Tasks with a due date also go to CalDAV if enabled (8.7).

If a personal note contains no tasks, only the `NOTE_` file is written.

**Spoken intro convention:** at the start of a long recording, Jake says what it is.
- Meeting: project, meeting type and attendees with roles, for example "Site meeting, Example House, with Ben the contractor and Sarah the client." Tron uses this to fill the header table and map speaker labels to names. If no intro is found, header fields are left as `[unknown]` and speakers stay as `Speaker 1`, `Speaker 2`.
- Personal note: "Note" plus an optional topic, for example "Notes, Example House" or "Notes, home". The topic becomes the default project for tasks in that note that do not name one.

After processing, move the audio to `processed/`. Keep audio for 30 days (configurable).

All processing is local. No audio or text leaves the server.

### 8.4 Markdown output

To-do example, `tasks/TODO_20261201_143210.md`:

```markdown
---
type: todo
source: soundgeezer
recorded: 2026-12-01T14:32:10
audio: TODO_20261201_143210.wav
project: Example House
due: 2026-12-05
---

# Chase structural engineer about the steel beam calcs

> Transcript: "Remind me to chase the structural engineer about the steel beam calcs for Example House by Friday."
```

Meeting example, `tasks/MEET_20261201_100000.md` (written only after Jake's review in 8.6):

```markdown
---
type: meeting
source: soundgeezer
recorded: 2026-12-01T10:00:00
duration_min: 47
audio: MEET_20261201_100000.wav
status: final
---

# Meeting minutes

| Field | Content |
|-------|---------|
| Project | Example House |
| Date | 2026-12-01 |
| Attendees | Jake White (designer), Ben (contractor), Sarah (client) |
| Meeting Type | Site - progress review |
| Minutes By | SoundGeezer / Tron, reviewed by Jake White |

## 1. Structural

| No. | Item | Action |
|-----|------|--------|
| 1.1 | Steel beam over kitchen opening: 203x133 UB to engineer's calcs, bearing on padstones both ends. | Ben |
| 1.2 | Revised calcs to be issued before steel is ordered. | Jake |

## 2. Programme

| No. | Item | Action |
|-----|------|--------|
| 2.1 | Roof to be watertight by 2026-12-19. | Ben |

## Transcript
**Jake:** ...
**Ben:** ...
```

### 8.5 Server config

`.env` or `config.toml`: token, inbox path, tasks path, processed path, audio retention days, LLM endpoint and model name, `CONFIRM_AFTER_TRANSCRIBE`, timezone, `DUE_TIME_DEFAULT`.

### 8.6 Meeting minutes review with Tron

The minutes follow Jake's meeting minutes skill (Part A creation, Part B critique with T1 to T8 triggers, Part C finalise). The skill has two checkpoints that need Jake's answers, so meeting processing pauses for him.

**Automatic (no Jake needed):**
1. Part A: draft minutes in numbered tables, grouped by topic or trade, one decision per item, active voice, owner on every item (or "Noted").
2. Part B: find duplicate or overlapping items and score each pair against T1 to T8.
   - 0 or 1 trigger: auto-merge, keeping every dimension, material, method, condition and owner.
   - 2 or more triggers: flag as a merge candidate for Jake.
3. Save the draft and the list of flagged pairs to `review/` (not `tasks/`) with `status: awaiting_review`.

*(clarified)* The worker first saves the transcript to `review/` with `status: awaiting_draft`. Tron picks it up, does steps 1 to 3, and changes the status to `awaiting_review`.

**Tron asks Jake (interactive):**
4. Tron tells Jake a meeting is ready for review, in its chat UI, by voice when he next talks to it, or as a notification.
5. Checkpoint 1: "Draft minutes for [project, date] are ready. Proceed to critique?" If no, the draft is finalised as it is.
6. Checkpoint 2: for each flagged pair, Tron reads both items and the triggers, for example: "Items 1.3 and 1.4 flagged: T1 different owners, T6 caveat. Merge these?" Jake answers yes or no, by voice or text.
7. Tron also asks about anything it could not resolve: unknown project name, unmatched speaker labels, owners it could not assign.

**Finalise:**
8. Part C: apply the decisions, renumber items, remove all flags and analysis notes, set `status: final`.
9. Write the final markdown to `tasks/`. Syncthing then delivers it to the daily driver.

**Rules:**
- Nothing reaches `tasks/` until Jake has answered every checkpoint.
- Drafts waiting in `review/` are listed when Jake asks Tron "anything to review?".
- If Jake has not reviewed a draft after 3 days, Tron reminds him once a day. Drafts never auto-finalise.
- The .docx output from the skill is not produced here. Jake makes a .docx from the final markdown when he needs one for issue.

### 8.7 Optional: phone reminders via CalDAV

Markdown in `tasks/` stays the source of truth. This adds phone reminders for to-dos that have a deadline.

- Server: Radicale (self-hosted CalDAV), on the Jetson or the existing server stack.
- When a to-do's markdown has a `due:` date, the worker also creates a VTODO on the CalDAV server:
  - `SUMMARY`: the task title
  - `DUE`: the due date (all-day unless a time was spoken)
  - `DESCRIPTION`: the transcript and the markdown file name
  - `UID`: derived from the audio file name, so reprocessing updates the same task and never duplicates it
  - `VALARM`: reminder at 09:00 on the due date
- To-dos without a due date do not create a VTODO.
- Meeting action items are not pushed in v1. Possible later: push action items owned by Jake that have a date.
- Ticking a task off on the phone does not change the markdown file in v1. The markdown is the record; the phone is the reminder.
- Config: `CALDAV_ENABLED` (default off), CalDAV URL, username, password, calendar name.
- Python library: `caldav`.

### 8.8 Delivery to the daily driver

- Syncthing runs on the Jetson and on Jake's daily driver.
- The Jetson `tasks/` folder is shared one-way (send only) to `SoundGeezer Inbox` on the daily driver.
- Jake reviews files there and drags them into project folders (or files them with FileUzi).
- To-dos arrive automatically. Meeting minutes arrive only after the Tron review in 8.6.

Write files atomically (write to a temp name, then rename) so the separate tasks repo never reads a half-written file.

### 8.9 Reminder list for the device *(new)*

`GET /reminders` (same bearer token as upload)

Returns every to-do in `tasks/` that has a `due:` date and is still open, soonest first:

```json
{
  "server_time": "2026-12-04T11:09:52",
  "server_unix": 1796382592,
  "reminders": [
    {
      "id": "TODO_20261201_143210",
      "title": "Chase structural engineer about the steel beam calcs",
      "project": "Example House",
      "due": "2026-12-05T17:00:00",
      "due_unix": 1796490000,
      "all_day": true
    }
  ]
}
```

- "Still open" means the markdown file exists in `tasks/` and its front matter does not say `status: done` (also accepted: `complete`, `completed`, `cancelled`, `done: true`, or any `completed:` value).
- Future deadlines are included so the device can set its wake timer.
- See the open questions in 6.6.

---

## 9. Build phases

**Phase 1: the 30-minute version**
- PLUS hold records a to-do WAV to SD.
- PWR press uploads everything in `/outbox/` to the server.
- Server stores the file and returns the hash; device moves matching files to `/trash/`.
- Plain text on screen, no face yet.
- Over-the-air (OTA) firmware updates over Wi-Fi, so only the first flash needs USB.
- Development setup: board plugged into the Jetson, Claude Code run on the Jetson so it can flash and read serial directly.
- Starts and self-tests with no SD card (5.5).

**Phase 2: SoundGeezer proper**
- Meeting mode on BOOT.
- Scheduled sync at 12:00 and 00:00 with deep sleep, retries, NTP.
- Trash purge after 24 hours; all hard rules in 6.4.
- Faces, blink, pencil wiggle, beeps.
- Crash recovery for `/recording/`.
- Deadline chirrup and reminder face (6.6).

**Phase 3: processing**
- Parakeet transcription and to-do markdown.
- Meeting diarisation and draft minutes into `review/`.
- Tron review flow: checkpoint questions, merge decisions, finalise to `tasks/`.
- Syncthing from `tasks/` to the daily driver.
- Optional: CalDAV reminders for to-dos with a due date (8.7).

**Later, if useful**
- Opus encoding on the device to cut upload size about tenfold (large meetings over a phone hotspot).
- Shake to wake, using the IMU.
- Use both mics for simple noise reduction.

---

## 10. Acceptance tests

1. Record a to-do, press sync: file appears on the server, hash matches, device moves it to `/trash/`.
2. Kill the server mid-upload: file stays in `/outbox/`, retried at the next sync, no duplicate on the server.
3. Tamper test: server returns a wrong hash: file stays in `/outbox/`.
4. Set the clock forward 24 hours: trash is purged on next wake; `/outbox/` untouched.
5. Pull power mid-recording: on next boot the file is repaired and queued.
6. Flat battery, then charge: no purging until NTP succeeds; recordings use `NOCLOCK` names.
7. No Wi-Fi at 12:00: retries every 30 minutes until 14:00, then sleeps to 00:00.
8. Fill the card: trash empties first, then card-full face; no `/outbox/` file deleted.
9. To-do markdown appears in `tasks/` with a sensible title within a few minutes of upload.
10. A 1-hour meeting produces draft minutes in `review/`, and nothing in `tasks/`.
11. Tron asks checkpoint 1, then one question per flagged pair; after the last answer the final minutes appear in `tasks/` with no flags left in.
12. Ignore a draft for 3 days: Tron reminds once a day; the draft is never finalised on its own.
13. A file written to `tasks/` appears in `SoundGeezer Inbox` on the daily driver once it is awake.
14. With CalDAV enabled, a to-do saying "by Friday" appears as a reminder on the phone for that Friday at 09:00; reprocessing the same audio does not create a duplicate.
15. A to-do with no deadline creates no CalDAV task.
16. A solo long recording with no intro, listing three jobs, produces one `NOTE_` file and three to-do files in `tasks/`, with no review questions from Tron.
17. A solo long recording that starts "Meeting with..." (for example a phone call on speaker) goes through the meeting review flow, because the intro overrides the speaker count.
18. A two-person recording that starts "Notes" is treated as a personal note.
19. *(new)* A to-do with a deadline that passes while the device sleeps: the device wakes, chirrups once and shows the reminder face with the task title.
20. *(new)* Mark that to-do `status: done` (or remove it from `tasks/`), then sync: the reminder is gone and there is no further chirrup.
21. *(new)* A deadline that passes at 23:00 does not chirrup until 07:00.
22. *(new)* With the clock invalid, no chirrups.
23. *(new)* Start with no SD card: the "no card" screen shows, the self-test screen works, a sync sets the clock and fetches reminders, and an over-the-air update succeeds.
