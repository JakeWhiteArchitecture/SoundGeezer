"""Deadline reminders for the recorder (requirements 6.6 / 8.9).

At every sync the recorder asks ``GET /reminders``.  The answer lists every
to-do in ``tasks/`` that has a ``due:`` date and is still open.  The recorder
keeps the list and chirrups when a deadline passes.

A to-do is "still open" while its markdown file
    * is still in the server's tasks/ folder, and
    * does not say  ``status: done``  (or ``done: true``) in its front matter.
So finishing a task = mark it done or remove the file; either stops the chirrup
after the recorder's next sync.
"""

from __future__ import annotations

from dataclasses import asdict, dataclass
from datetime import date, datetime, time
from pathlib import Path
from zoneinfo import ZoneInfo

from .markdown import first_heading, parse_front_matter

_DONE_WORDS = {"done", "complete", "completed", "cancelled", "canceled"}
_TRUE_WORDS = {"true", "yes", "1"}


@dataclass(frozen=True)
class Reminder:
    id: str  # markdown file name without .md
    title: str
    project: str
    due: str  # local time, e.g. "2026-12-05T17:00:00"
    due_unix: int  # the same moment as seconds since 1970 (easy for the device)
    all_day: bool  # True when only a date was spoken


def parse_due(value: str, default_time: time) -> tuple[datetime, bool] | None:
    """Read a ``due:`` value.  Returns (local date+time, was it date-only?)."""
    value = value.strip()
    if not value:
        return None
    try:
        if len(value) <= 10:  # "2026-12-05"
            return datetime.combine(date.fromisoformat(value), default_time), True
        return datetime.fromisoformat(value), False
    except ValueError:
        return None


def is_done(front: dict[str, str]) -> bool:
    if front.get("status", "").lower() in _DONE_WORDS:
        return True
    if front.get("done", "").lower() in _TRUE_WORDS:
        return True
    return bool(front.get("completed", "").strip())


def open_reminders(tasks_dir: Path, timezone: str, due_time_default: str) -> list[Reminder]:
    """Every open to-do with a deadline, soonest first."""
    zone = ZoneInfo(timezone)
    default_time = time.fromisoformat(due_time_default)
    found: list[Reminder] = []

    for path in sorted(tasks_dir.glob("*.md")):
        try:
            front, body = parse_front_matter(path.read_text(encoding="utf-8"))
        except (OSError, UnicodeDecodeError):
            continue
        if front.get("type") != "todo" or is_done(front):
            continue
        parsed = parse_due(front.get("due", ""), default_time)
        if parsed is None:
            continue
        due, all_day = parsed
        if due.tzinfo is None:
            due = due.replace(tzinfo=zone)
        found.append(
            Reminder(
                id=path.stem,
                title=first_heading(body) or path.stem,
                project=front.get("project", ""),
                due=due.astimezone(zone).replace(tzinfo=None).isoformat(timespec="seconds"),
                due_unix=int(due.timestamp()),
                all_day=all_day,
            )
        )

    found.sort(key=lambda reminder: reminder.due_unix)
    return found


def reminders_as_dicts(reminders: list[Reminder]) -> list[dict]:
    return [asdict(reminder) for reminder in reminders]
