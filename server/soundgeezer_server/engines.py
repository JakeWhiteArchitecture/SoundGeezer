"""The "smart" parts of processing, as plug-in slots (phase 3).

The worker does not care HOW speech becomes text - it just calls
``transcriber.transcribe(path)``.  That keeps the heavy engines (Parakeet,
pyannote, the local LLM) out of the rest of the code, and lets the tests use
simple fakes.

Nothing in here is wired to a real engine yet.  To add one, write a class with
the same methods and hand it to ``Worker`` in ``worker.py``.
All processing must stay local: no audio or text leaves the server.
"""

from __future__ import annotations

from dataclasses import dataclass, field
from datetime import date, datetime
from pathlib import Path
from typing import Protocol


@dataclass
class Segment:
    """One stretch of speech by one speaker."""

    speaker: str  # "Speaker 1", "Speaker 2", ... until names are known
    text: str
    start_s: float = 0.0
    end_s: float = 0.0


@dataclass
class Transcript:
    text: str  # everything that was said, as one string
    segments: list[Segment] = field(default_factory=list)
    duration_s: float = 0.0

    @property
    def speaker_count(self) -> int:
        return len({segment.speaker for segment in self.segments}) or 1


@dataclass
class ExtractedTask:
    """What the LLM pulls out of a spoken to-do."""

    title: str
    project: str | None = None
    due: date | datetime | None = None
    quote: str = ""  # the bit of transcript this task came from


class Transcriber(Protocol):
    def transcribe(self, audio: Path) -> Transcript:
        """Speech to text (Parakeet, the same engine as PyKeeta)."""


class Diariser(Protocol):
    def label_speakers(self, audio: Path, transcript: Transcript) -> Transcript:
        """Fill in who said what (pyannote or similar, running locally)."""


class TaskExtractor(Protocol):
    def one_task(self, transcript: str, today: date) -> ExtractedTask:
        """A clean title, plus project and due date if they were spoken."""

    def all_tasks(self, transcript: str, today: date, default_project: str | None) -> list[ExtractedTask]:
        """Every separate task in a personal note (may be an empty list)."""

    def summarise(self, transcript: str) -> str:
        """A short tidy summary of a personal note."""


class NotReady:
    """Stands in for an engine that has not been connected yet."""

    def __init__(self, what: str):
        self._what = what

    def __getattr__(self, name: str):
        raise NotImplementedError(
            f"{self._what} is not connected yet (phase 3). See server/soundgeezer_server/engines.py."
        )
