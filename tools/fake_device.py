#!/usr/bin/env python3
"""A pretend SoundGeezer recorder, for testing the server without the device.

It follows the same rules as the firmware (requirements 6.2):
    * work out the SHA-256 of each file in outbox/
    * POST it to the server
    * ONLY if the server's hash matches, move the file to trash/
    * anything else: leave it in outbox/ and carry on

Examples (run from the repo root, with the server already running):

    # make a 3-second test recording, then sync it
    python3 tools/fake_device.py record
    python3 tools/fake_device.py sync --url http://127.0.0.1:8765 --token YOUR_TOKEN

    # see which deadline reminders the device would be given
    python3 tools/fake_device.py reminders --url http://127.0.0.1:8765 --token YOUR_TOKEN

Needs nothing but Python 3 (no extra packages).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import struct
import sys
import time
import urllib.error
import urllib.request
import wave
from pathlib import Path

DEFAULT_CARD = Path("fake_sd_card")  # stands in for the SD card


def folders(card: Path) -> tuple[Path, Path]:
    outbox, trash = card / "outbox", card / "trash"
    outbox.mkdir(parents=True, exist_ok=True)
    trash.mkdir(parents=True, exist_ok=True)
    return outbox, trash


def cmd_record(args) -> int:
    """Write a short beep as a WAV file in outbox/ (16 kHz, 16-bit, mono)."""
    outbox, _ = folders(args.card)
    prefix = "MEET" if args.meeting else "TODO"
    path = outbox / f"{prefix}_{time.strftime('%Y%m%d_%H%M%S')}.wav"
    rate = 16000
    with wave.open(str(path), "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(rate)
        for n in range(int(rate * args.seconds)):
            sample = int(8000 * math.sin(2 * math.pi * 440 * n / rate))
            wav.writeframes(struct.pack("<h", sample))
    print(f"recorded {path}")
    return 0


def sha256_of(path: Path) -> str:
    hasher = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(64 * 1024), b""):
            hasher.update(chunk)
    return hasher.hexdigest()


def upload(url: str, token: str, path: Path, device_hash: str) -> tuple[bool, str]:
    """Send one file.  Returns (confirmed?, what happened)."""
    request = urllib.request.Request(
        url.rstrip("/") + "/upload",
        data=open(path, "rb"),  # streamed from disk, never all in memory
        method="POST",
        headers={
            "Authorization": f"Bearer {token}",
            "X-Filename": path.name,
            "X-SHA256": device_hash,
            "X-Recorded-Type": "todo" if path.name.startswith("TODO") else "meeting",
            "Content-Type": "audio/wav",
            "Content-Length": str(path.stat().st_size),
        },
    )
    try:
        with urllib.request.urlopen(request, timeout=60) as reply:
            answer = json.load(reply)
    except urllib.error.HTTPError as error:
        return False, f"server said {error.code}: {error.read().decode(errors='replace')[:200]}"
    except (urllib.error.URLError, OSError, ValueError) as error:
        return False, f"could not upload: {error}"

    # THE rule: only an exact hash match counts.
    if answer.get("status") == "stored" and answer.get("sha256") == device_hash:
        return True, "confirmed"
    return False, f"not confirmed, server replied {answer}"


def cmd_sync(args) -> int:
    outbox, trash = folders(args.card)
    # Oldest first: sort by the time part of the name, not the TODO_/MEET_ prefix.
    waiting = sorted(outbox.glob("*.wav"), key=lambda p: p.name.split("_", 1)[-1])
    if not waiting:
        print("outbox is empty")
        return 0

    confirmed = 0
    for number, path in enumerate(waiting, start=1):
        device_hash = sha256_of(path)
        ok, what = upload(args.url, args.token, path, device_hash)
        print(f"{number} of {len(waiting)}  {path.name}: {what}")
        if ok:
            path.rename(trash / f"{int(time.time())}__{path.name}")
            confirmed += 1

    print(f"{confirmed} confirmed, {len(waiting) - confirmed} left in outbox")
    return 0 if confirmed == len(waiting) else 1


def cmd_reminders(args) -> int:
    request = urllib.request.Request(
        args.url.rstrip("/") + "/reminders",
        headers={"Authorization": f"Bearer {args.token}"},
    )
    with urllib.request.urlopen(request, timeout=30) as reply:
        answer = json.load(reply)
    now = answer["server_unix"]
    for reminder in answer["reminders"]:
        state = "OVERDUE -> chirrup" if reminder["due_unix"] <= now else "upcoming"
        print(f"{reminder['due']}  {state:18}  {reminder['title']}")
    if not answer["reminders"]:
        print("no open to-dos with a deadline")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Pretend SoundGeezer recorder.")
    parser.add_argument("--card", type=Path, default=DEFAULT_CARD, help="folder that stands in for the SD card")
    commands = parser.add_subparsers(dest="command", required=True)

    record = commands.add_parser("record", help="make a test recording in outbox/")
    record.add_argument("--seconds", type=float, default=3.0)
    record.add_argument("--meeting", action="store_true", help="make a MEET_ file instead of a TODO_")
    record.set_defaults(run=cmd_record)

    for name, run, text in (
        ("sync", cmd_sync, "upload everything in outbox/"),
        ("reminders", cmd_reminders, "list deadline reminders"),
    ):
        sub = commands.add_parser(name, help=text)
        sub.add_argument("--url", default="http://127.0.0.1:8765")
        sub.add_argument("--token", required=True)
        sub.set_defaults(run=run)

    args = parser.parse_args()
    return args.run(args)


if __name__ == "__main__":
    sys.exit(main())
