# SoundGeezer

A pocket voice recorder for to-do notes and meeting recordings. It records to an
SD card, syncs to a home server, and the server turns each recording into a
markdown file in a `tasks` folder. If a to-do's deadline passes without it being
done, the recorder chirrups and shows a reminder.

The recorder is a Waveshare ESP32-S3-ePaper-1.54 (V2): a small board with an
e-paper screen, a microphone, a speaker, two buttons and a battery.

![The recorder's screens](docs/screens/screens.png)

(The requirements were written under the name "SoundBoy".)

## What is in here

| Folder | What it is | State |
|---|---|---|
| [docs/REQUIREMENTS.md](docs/REQUIREMENTS.md) | What it has to do | Updated for the e-paper board, the deadline chirrup and no-SD-card behaviour |
| [docs/HARDWARE.md](docs/HARDWARE.md) | The board's pins, power, clock chip, screen and lights | From Waveshare's demo code and schematic, not yet checked on a board |
| [docs/screens/screens.png](docs/screens/screens.png) | Every screen, drawn by the firmware's own code on a computer | Regenerate with `sh firmware/preview_screens.sh` |
| [docs/USB_VIRTUALBOX.md](docs/USB_VIRTUALBOX.md) | Getting the board to show up inside a VirtualBox VM | |
| [server/](server/) | The home server (Python, FastAPI) | Upload and reminders work and are tested. Transcription is a skeleton |
| [firmware/](firmware/) | The recorder firmware (PlatformIO) | Written, **never compiled for the board or run on it**. See its README |
| [tools/fake_device.py](tools/fake_device.py) | A pretend recorder for testing the server | Works |
| [vendor/waveshare-epaper-demo/](vendor/waveshare-epaper-demo/) | Waveshare's own example code, factory firmware and schematic for the board | Reference copy, unchanged. Not part of our build |

## Try the server (no recorder needed)

```bash
cd server
python3 -m venv .venv
.venv/bin/pip install -e ".[dev]"
cp .env.example .env
```

Edit `.env` and set `SOUNDGEEZER_TOKEN` to something long and random, then:

```bash
.venv/bin/python -m soundgeezer_server
```

In another terminal, from the repo root, make a test recording and sync it:

```bash
python3 tools/fake_device.py record
```

```bash
python3 tools/fake_device.py sync --token YOUR_TOKEN
```

The file should move from `fake_sd_card/outbox/` to `fake_sd_card/trash/`, and
appear in the server's `data/inbox/`.

Run the server's tests:

```bash
cd server && .venv/bin/python -m pytest
```

## How the pieces talk

```
recorder                         server                          daily driver
--------                         ------                          ------------
/outbox/TODO_...wav  --POST /upload (with SHA-256)-->  inbox/
                     <--{"status":"stored","sha256"}--
moves file to /trash/ only if the hashes match
                                 worker: transcribe -> tasks/*.md  --Syncthing-->  SoundGeezer Inbox
                     --GET /reminders-->
                     <--open to-dos with a deadline--
chirrups when a deadline passes
```

## Build phases

1. **Phase 1:** record, sync on a button press, simple faces on the e-paper
   screen, over-the-air updates. Server side done; firmware written and
   waiting for its first build.
2. **Phase 2:** scheduled sync with deep sleep, deadline chirrup. Written;
   deep sleep is switched off until it has been proven on battery.
3. **Phase 3:** transcription (Parakeet), speaker labelling, the local LLM, the
   Tron meeting review, CalDAV. The worker and file formats are written and
   tested with stand-in engines; the real engines are not connected.

## Open questions

See section 6.6 of the requirements: how a task gets marked complete, whether
the chirrup should repeat, and what time a date-only deadline counts from.
