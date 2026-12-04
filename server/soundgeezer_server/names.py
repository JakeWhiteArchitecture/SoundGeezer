"""File names used by the recorder.

    TODO_20261201_143210.wav        a to-do note
    MEET_20261201_100000.wav        a long recording (meeting or personal note)
    TODO_NOCLOCK_12_48211.wav       recorded while the device clock was not set

Anything that does not look exactly like one of these is refused, which also
stops a bad name such as ``../../etc/passwd`` from escaping the inbox folder.
"""

from __future__ import annotations

import re
from dataclasses import dataclass
from datetime import datetime

_NAME = re.compile(
    r"^(?P<kind>TODO|MEET)_"
    r"(?:(?P<stamp>\d{8}_\d{6})|NOCLOCK_(?P<boot>\d{1,10})_(?P<millis>\d{1,12}))"
    r"\.wav$"
)

# What the recorder sends in the X-Recorded-Type header for each prefix.
KIND_TO_TYPE = {"TODO": "todo", "MEET": "meeting"}


@dataclass(frozen=True)
class RecordingName:
    filename: str  # e.g. "TODO_20261201_143210.wav"
    kind: str  # "TODO" or "MEET"
    recorded: datetime | None  # local time, or None for NOCLOCK files

    @property
    def stem(self) -> str:
        """The name without ``.wav`` - used for the markdown file name."""
        return self.filename[: -len(".wav")]

    @property
    def recorded_type(self) -> str:
        return KIND_TO_TYPE[self.kind]

    @property
    def has_clock(self) -> bool:
        return self.recorded is not None


def parse_recording_name(filename: str) -> RecordingName | None:
    """Return the parts of a recorder file name, or None if it is not valid."""
    match = _NAME.match(filename or "")
    if not match:
        return None

    recorded = None
    if match["stamp"]:
        try:
            recorded = datetime.strptime(match["stamp"], "%Y%m%d_%H%M%S")
        except ValueError:
            return None  # right shape but not a real date, e.g. month 13

    return RecordingName(filename=filename, kind=match["kind"], recorded=recorded)
