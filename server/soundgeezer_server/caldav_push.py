"""Optional phone reminders through CalDAV (requirements 8.7).

Markdown in tasks/ stays the source of truth; this only adds a reminder on the
phone for to-dos that have a due date.

``build_vtodo`` is plain text-building and is tested.
``push_todo`` talks to the CalDAV server and has NOT been tried against a real
Radicale yet - treat it as a starting point for phase 3.
"""

from __future__ import annotations

import hashlib
from datetime import datetime, timezone

from .config import Settings
from .markdown import Todo


def uid_for(audio_filename: str) -> str:
    """The same audio file always gives the same UID, so reprocessing updates
    the existing phone task instead of adding a duplicate."""
    digest = hashlib.sha256(audio_filename.encode("utf-8")).hexdigest()[:32]
    return f"soundgeezer-{digest}"


def _escape(text: str) -> str:
    return (
        text.replace("\\", "\\\\").replace(";", "\\;").replace(",", "\\,").replace("\n", "\\n")
    )


def build_vtodo(todo: Todo, uid_source: str | None = None) -> str | None:
    """The iCalendar text for one to-do, or None if it has no due date."""
    if todo.due is None:
        return None

    if isinstance(todo.due, datetime):
        due_line = f"DUE:{todo.due.strftime('%Y%m%dT%H%M%S')}"
        alarm_day = todo.due.date()
    else:
        due_line = f"DUE;VALUE=DATE:{todo.due.strftime('%Y%m%d')}"
        alarm_day = todo.due

    stamp = datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ")
    description = f'Transcript: "{todo.transcript.strip()}"\nFile: {todo.stem}.md'
    lines = [
        "BEGIN:VCALENDAR",
        "VERSION:2.0",
        "PRODID:-//SoundGeezer//EN",
        "BEGIN:VTODO",
        f"UID:{uid_for(uid_source or todo.audio)}",
        f"DTSTAMP:{stamp}",
        f"SUMMARY:{_escape(todo.title)}",
        due_line,
        f"DESCRIPTION:{_escape(description)}",
        "BEGIN:VALARM",
        "ACTION:DISPLAY",
        f"DESCRIPTION:{_escape(todo.title)}",
        # Reminder at 09:00 (local "floating" time) on the due date.
        f"TRIGGER;VALUE=DATE-TIME:{alarm_day.strftime('%Y%m%d')}T090000",
        "END:VALARM",
        "END:VTODO",
        "END:VCALENDAR",
    ]
    return "\r\n".join(lines) + "\r\n"


def push_todo(settings: Settings, todo: Todo, uid_source: str | None = None) -> bool:
    """Create or update the phone reminder.  Returns True if one was sent."""
    if not settings.caldav_enabled:
        return False
    ical = build_vtodo(todo, uid_source)
    if ical is None:
        return False  # no due date -> no phone task

    import caldav  # only needed when CalDAV is switched on

    with caldav.DAVClient(
        url=settings.caldav_url,
        username=settings.caldav_username,
        password=settings.caldav_password,
    ) as client:
        calendar = client.principal().calendar(name=settings.caldav_calendar)
        calendar.save_todo(ical)
    return True
