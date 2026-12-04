"""The inbox worker (requirements 8.3) - phase 3.

Watches ``inbox/`` and turns each recording into markdown:

    TODO_*.wav   -> one to-do file in tasks/
    MEET_*.wav   -> personal note:  NOTE_ file + one to-do per task in tasks/
                    meeting:        transcript saved to review/ for Tron + Jake
                                    (NOTHING goes to tasks/ until Jake has answered)

The audio then moves to ``processed/`` and is deleted after 30 days.

The speech-to-text, speaker labelling and LLM parts are plug-ins (engines.py).
Until they are connected the worker stays switched off
(``SOUNDGEEZER_WORKER_ENABLED=false``) and uploads simply wait in inbox/.
"""

from __future__ import annotations

import logging
import os
import time
import wave
from datetime import date, datetime, timedelta
from pathlib import Path

from . import caldav_push, review
from .classify import MEETING, classify_long_recording
from .config import Settings
from .engines import Diariser, NotReady, TaskExtractor, Transcriber, Transcript
from .markdown import Note, Todo, write_note, write_todo
from .names import RecordingName, parse_recording_name
from .uploads import read_ledger

log = logging.getLogger("soundgeezer.worker")


def wav_duration_s(path: Path) -> float:
    """Length of a WAV file in seconds (0 if it cannot be read)."""
    try:
        with wave.open(str(path), "rb") as wav:
            return wav.getnframes() / float(wav.getframerate() or 1)
    except (wave.Error, OSError, EOFError):
        return 0.0


def speaker_script(transcript: Transcript) -> str:
    """Render who-said-what as ``**Speaker 1:** ...`` lines."""
    if not transcript.segments:
        return transcript.text.strip()
    return "\n\n".join(f"**{seg.speaker}:** {seg.text.strip()}" for seg in transcript.segments)


class Worker:
    def __init__(
        self,
        settings: Settings,
        transcriber: Transcriber | None = None,
        diariser: Diariser | None = None,
        extractor: TaskExtractor | None = None,
    ):
        self.settings = settings
        self.transcriber = transcriber or NotReady("The transcriber (Parakeet)")
        self.diariser = diariser or NotReady("The speaker labeller (pyannote)")
        self.extractor = extractor or NotReady("The local LLM task extractor")
        self._failed: dict[str, float] = {}  # file name -> when to try again

    # ------------------------------------------------------------------
    # one file
    # ------------------------------------------------------------------

    def process_file(self, audio: Path) -> list[Path]:
        """Process one recording.  Returns the markdown files it wrote."""
        name = parse_recording_name(audio.name)
        if name is None:
            raise ValueError(f"not a recorder file name: {audio.name}")

        if name.kind == "TODO":
            written = self._process_todo(audio, name)
        else:
            written = self._process_long_recording(audio, name)

        # Only now, with the markdown safely written, does the audio leave inbox/.
        self.settings.processed_dir.mkdir(parents=True, exist_ok=True)
        os.replace(audio, self.settings.processed_dir / audio.name)
        return written

    def _received_time(self, name: RecordingName) -> datetime | None:
        """For NOCLOCK files: when the server received the upload."""
        entry = read_ledger(self.settings).get(name.filename)
        if entry and entry.get("received"):
            return datetime.fromisoformat(entry["received"]).astimezone().replace(tzinfo=None)
        return None

    def _today_for(self, name: RecordingName) -> date:
        """'By Friday' means the Friday after the recording was MADE."""
        return (name.recorded or datetime.now()).date()

    def _process_todo(self, audio: Path, name: RecordingName) -> list[Path]:
        transcript = self.transcriber.transcribe(audio)
        task = self.extractor.one_task(transcript.text, self._today_for(name))
        todo = Todo(
            stem=name.stem,
            title=task.title,
            transcript=transcript.text,
            recorded=name.recorded,
            received=None if name.has_clock else self._received_time(name),
            audio=name.filename,
            project=task.project,
            due=task.due,
        )
        path = write_todo(self.settings.tasks_path, todo)
        self._push_reminder(todo, uid_source=name.filename)
        return [path]

    def _process_long_recording(self, audio: Path, name: RecordingName) -> list[Path]:
        transcript = self.transcriber.transcribe(audio)
        transcript = self.diariser.label_speakers(audio, transcript)
        verdict = classify_long_recording(transcript.text, transcript.speaker_count)
        duration_min = round((transcript.duration_s or wav_duration_s(audio)) / 60)

        if verdict.kind == MEETING:
            # Hand over to Tron.  It drafts the minutes, asks Jake the checkpoint
            # questions, and only then writes to tasks/ (see review.py).
            review.save_draft(
                self.settings.review_dir,
                name.stem,
                front={
                    "type": "meeting",
                    "source": "soundgeezer",
                    "recorded": name.recorded,
                    "duration_min": duration_min,
                    "audio": name.filename,
                    "classified_by": verdict.classified_by,
                },
                body="## Transcript\n\n" + speaker_script(transcript),
                status=review.AWAITING_DRAFT,
            )
            return []  # nothing in tasks/ yet - that is the point

        # ---- personal note: fully automatic ----
        stamp = name.stem[len("MEET_") :]
        note_stem = f"NOTE_{stamp}"
        tasks = self.extractor.all_tasks(transcript.text, self._today_for(name), verdict.topic)

        written: list[Path] = []
        task_files: list[tuple[str, str]] = []
        for number, task in enumerate(tasks, start=1):
            todo = Todo(
                stem=f"TODO_{stamp}_{number:02d}",
                title=task.title,
                transcript=task.quote or transcript.text,
                recorded=name.recorded,
                received=None if name.has_clock else self._received_time(name),
                audio=name.filename,
                project=task.project or verdict.topic,
                due=task.due,
                from_note=f"{note_stem}.md",
            )
            written.append(write_todo(self.settings.tasks_path, todo))
            task_files.append((todo.title, f"{todo.stem}.md"))
            self._push_reminder(todo, uid_source=f"{name.filename}#{number}")

        note = Note(
            stem=note_stem,
            summary=self.extractor.summarise(transcript.text),
            transcript=speaker_script(transcript),
            recorded=name.recorded,
            audio=name.filename,
            classified_by=verdict.classified_by,
            topic=verdict.topic,
            duration_min=duration_min,
            task_files=task_files,
        )
        written.append(write_note(self.settings.tasks_path, note))
        return written

    def _push_reminder(self, todo: Todo, uid_source: str) -> None:
        """Phone reminder.  A CalDAV hiccup must never stop the markdown."""
        if not self.settings.caldav_enabled:
            return
        try:
            caldav_push.push_todo(self.settings, todo, uid_source)
        except Exception:
            log.exception("CalDAV push failed for %s (markdown is still written)", todo.stem)

    # ------------------------------------------------------------------
    # the loop
    # ------------------------------------------------------------------

    def waiting_files(self) -> list[Path]:
        """Recordings in inbox/, oldest first (by the time part of the name)."""
        files = [p for p in self.settings.inbox_dir.glob("*.wav") if p.is_file()]
        return sorted(files, key=lambda p: p.name.split("_", 1)[-1])

    def run_once(self) -> int:
        """Process everything that is waiting.  Returns how many succeeded."""
        done = 0
        for audio in self.waiting_files():
            if self._failed.get(audio.name, 0) > time.monotonic():
                continue  # failed recently: give it a rest
            try:
                written = self.process_file(audio)
                log.info("processed %s -> %s", audio.name, [p.name for p in written] or "review/")
                self._failed.pop(audio.name, None)
                done += 1
            except Exception:
                # Leave the audio in inbox/ and try again in 10 minutes.
                log.exception("could not process %s (left in inbox)", audio.name)
                self._failed[audio.name] = time.monotonic() + 600
        return done

    def purge_old_audio(self) -> int:
        """Delete processed audio older than the retention time (default 30 days)."""
        cutoff = time.time() - timedelta(days=self.settings.audio_retention_days).total_seconds()
        removed = 0
        for audio in self.settings.processed_dir.glob("*.wav"):
            if audio.stat().st_mtime < cutoff:
                audio.unlink()
                removed += 1
        return removed

    def run_forever(self, poll_seconds: float = 5.0) -> None:
        last_purge = 0.0
        while True:
            self.run_once()
            if time.monotonic() - last_purge > 3600:
                self.purge_old_audio()
                last_purge = time.monotonic()
            time.sleep(poll_seconds)
