"""Receiving a recording safely (requirements 8.2).

The promise this file keeps:  the server only ever says "stored" for a file
that is completely on disk and whose SHA-256 it has worked out itself.  The
recorder moves a file to its trash only when that hash matches its own, so a
wrong "stored" here could lose a recording for good.

Steps for one upload:
    1. write the incoming bytes to  inbox/.partial/<name>.<random>
    2. work out the SHA-256 as the bytes arrive
    3. flush to disk (fsync), then rename into  inbox/<name>
    4. note the name + hash in the ledger (received.jsonl)
"""

from __future__ import annotations

import hashlib
import json
import os
import secrets
import threading
from dataclasses import dataclass
from datetime import datetime, timezone
from pathlib import Path
from typing import AsyncIterator

from .config import Settings
from .names import RecordingName


class HashMismatch(Exception):
    """The recorder's hash and ours differ: the file was damaged on the way."""

    def __init__(self, client_sha256: str, server_sha256: str):
        super().__init__("hash mismatch")
        self.client_sha256 = client_sha256
        self.server_sha256 = server_sha256


class NameConflict(Exception):
    """We already hold a DIFFERENT file with this name.  Never overwrite it."""

    def __init__(self, existing_sha256: str, server_sha256: str):
        super().__init__("a different file with this name already exists")
        self.existing_sha256 = existing_sha256
        self.server_sha256 = server_sha256


@dataclass(frozen=True)
class StoredUpload:
    sha256: str
    already_had_it: bool  # True when this was a repeat of an earlier upload


# Only one upload may do the "check ledger, then move into place" step at a time.
_finish_lock = threading.Lock()


def _fsync_folder(folder: Path) -> None:
    """Make a rename survive a power cut (Linux needs the folder flushed too)."""
    try:
        fd = os.open(folder, os.O_RDONLY)
    except OSError:
        return
    try:
        os.fsync(fd)
    except OSError:
        pass
    finally:
        os.close(fd)


def read_ledger(settings: Settings) -> dict[str, dict]:
    """Return {filename: ledger entry} for every upload accepted so far."""
    entries: dict[str, dict] = {}
    try:
        with open(settings.ledger_path, encoding="utf-8") as ledger:
            for line in ledger:
                line = line.strip()
                if not line:
                    continue
                try:
                    entry = json.loads(line)
                except json.JSONDecodeError:
                    continue  # a half-written last line after a crash: skip it
                entries[entry["filename"]] = entry
    except FileNotFoundError:
        pass
    return entries


def _append_ledger(settings: Settings, entry: dict) -> None:
    with open(settings.ledger_path, "a", encoding="utf-8") as ledger:
        ledger.write(json.dumps(entry) + "\n")
        ledger.flush()
        os.fsync(ledger.fileno())


async def store_upload(
    settings: Settings,
    name: RecordingName,
    client_sha256: str,
    body: AsyncIterator[bytes],
) -> StoredUpload:
    """Save one uploaded recording.  Raises HashMismatch or NameConflict."""
    settings.make_folders()
    client_sha256 = client_sha256.strip().lower()

    # A random ending so two uploads of the same name cannot trip over each other.
    partial = settings.partial_dir / f"{name.filename}.{secrets.token_hex(4)}"
    hasher = hashlib.sha256()
    size = 0

    try:
        with open(partial, "wb") as out:
            async for chunk in body:
                hasher.update(chunk)
                out.write(chunk)
                size += len(chunk)
            out.flush()
            os.fsync(out.fileno())

        server_sha256 = hasher.hexdigest()

        if server_sha256 != client_sha256:
            raise HashMismatch(client_sha256, server_sha256)

        with _finish_lock:
            earlier = read_ledger(settings).get(name.filename)
            if earlier is not None:
                if earlier["sha256"] == server_sha256:
                    # A retried upload of a file we already have: safe to say yes.
                    return StoredUpload(server_sha256, already_had_it=True)
                raise NameConflict(earlier["sha256"], server_sha256)

            final = settings.inbox_dir / name.filename
            os.replace(partial, final)
            _fsync_folder(settings.inbox_dir)
            _append_ledger(
                settings,
                {
                    "filename": name.filename,
                    "sha256": server_sha256,
                    "bytes": size,
                    "type": name.recorded_type,
                    # NOCLOCK files have no time in their name, so this is the
                    # only record of roughly when they were made.
                    "received": datetime.now(timezone.utc).isoformat(timespec="seconds"),
                },
            )
        return StoredUpload(server_sha256, already_had_it=False)
    finally:
        # If anything went wrong (or it was a repeat) the partial is still here.
        partial.unlink(missing_ok=True)
