"""Is a long recording a meeting or a personal note?  (requirements 8.3)

Rule 1 - the spoken intro wins:
    starts with "Meeting" / "Site meeting"      -> meeting
    starts with "Note" / "Notes" / "To-dos"     -> personal note
Rule 2 - no intro: one speaker is a note, two or more is a meeting.

The answer and the reason both go into the markdown front matter.
"""

from __future__ import annotations

import re
from dataclasses import dataclass

MEETING = "meeting"
NOTE = "note"

# What the first few words must look like.  Speech-to-text is loose about
# spelling, so "to-dos", "to dos", "todos" and "to do's" all count.
_MEETING_INTRO = re.compile(r"^(site\s+)?meeting\b", re.IGNORECASE)
_NOTE_INTRO = re.compile(r"^(notes?|to[\s-]?do'?s?)\b", re.IGNORECASE)


@dataclass(frozen=True)
class Classification:
    kind: str  # MEETING or NOTE
    classified_by: str  # "intro" or "speakers"
    topic: str | None = None  # for notes: the default project, if one was spoken


def _clean_start(transcript: str) -> str:
    """The transcript with leading spaces, quotes and filler ('um', 'ok') removed."""
    text = transcript.strip().lstrip("\"'“‘ ")
    return re.sub(r"^((um+|uh+|er+|ok(ay)?|right|so)[\s,.]+)+", "", text, flags=re.IGNORECASE)


def _note_topic(start: str) -> str | None:
    """Pull 'Example House' out of 'Notes, Example House. First thing...'."""
    match = _NOTE_INTRO.match(start)
    if not match:
        return None
    rest = start[match.end() :]
    first_sentence = re.split(r"[.!?\n]", rest, maxsplit=1)[0]
    topic = first_sentence.strip(" ,:;-")
    topic = re.sub(r"^(for|on|about)\s+", "", topic, flags=re.IGNORECASE)
    # A long "topic" is really the note itself starting, not a topic.
    if not topic or len(topic.split()) > 6:
        return None
    return topic


def classify_long_recording(transcript: str, speaker_count: int) -> Classification:
    start = _clean_start(transcript)

    if _MEETING_INTRO.match(start):
        return Classification(MEETING, "intro")
    if _NOTE_INTRO.match(start):
        return Classification(NOTE, "intro", topic=_note_topic(start))

    if speaker_count >= 2:
        return Classification(MEETING, "speakers")
    return Classification(NOTE, "speakers")
