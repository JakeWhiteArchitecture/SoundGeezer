"""Writing (and reading back) the markdown files in ``tasks/``.

Every file starts with "front matter" - a few ``key: value`` lines between two
``---`` lines - followed by the readable text (requirements 8.4).

Files are written atomically: the text goes to a hidden temp file first and is
then renamed into place, so nothing ever sees a half-written file.
"""

from __future__ import annotations

import os
import secrets
from dataclasses import dataclass, field
from datetime import date, datetime
from pathlib import Path

SOURCE = "soundgeezer"


# --------------------------------------------------------------------------
# front matter
# --------------------------------------------------------------------------

def _format_value(value) -> str:
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, datetime):
        return value.isoformat(timespec="seconds")
    if isinstance(value, date):
        return value.isoformat()
    return str(value)


def render_front_matter(fields: dict) -> str:
    """Turn a dict into the ``---`` block.  Empty (None) values are left out."""
    lines = ["---"]
    for key, value in fields.items():
        if value is None or value == "":
            continue
        lines.append(f"{key}: {_format_value(value)}")
    lines.append("---")
    return "\n".join(lines) + "\n"


def parse_front_matter(text: str) -> tuple[dict[str, str], str]:
    """Split markdown text into (front matter dict, the rest of the text).

    Only simple ``key: value`` lines are understood, which is all we write.
    """
    lines = text.splitlines()
    if not lines or lines[0].strip() != "---":
        return {}, text

    fields: dict[str, str] = {}
    for index in range(1, len(lines)):
        line = lines[index]
        if line.strip() == "---":
            return fields, "\n".join(lines[index + 1 :])
        if ":" in line:
            key, _, value = line.partition(":")
            fields[key.strip()] = value.strip()
    return {}, text  # no closing "---": treat it as plain text


def first_heading(body: str) -> str:
    """The text of the first ``# Heading`` line, or '' if there is none."""
    for line in body.splitlines():
        if line.startswith("# "):
            return line[2:].strip()
    return ""


# --------------------------------------------------------------------------
# writing files
# --------------------------------------------------------------------------

def write_atomic(path: Path, text: str) -> None:
    """Write ``text`` to ``path`` so that it appears all at once."""
    path.parent.mkdir(parents=True, exist_ok=True)
    # The leading dot + .tmp ending keeps Syncthing and other readers away.
    temp = path.with_name(f".{path.name}.{secrets.token_hex(4)}.tmp")
    try:
        with open(temp, "w", encoding="utf-8") as out:
            out.write(text)
            out.flush()
            os.fsync(out.fileno())
        os.replace(temp, path)
    finally:
        temp.unlink(missing_ok=True)


# --------------------------------------------------------------------------
# the three kinds of file
# --------------------------------------------------------------------------

@dataclass
class Todo:
    """One task, ready to be written as ``tasks/<stem>.md``."""

    stem: str  # file name without .md, e.g. "TODO_20261201_143210"
    title: str
    transcript: str
    recorded: datetime | None  # None when the device clock was not set
    audio: str  # the .wav file name
    project: str | None = None
    due: date | datetime | None = None
    received: datetime | None = None  # used when ``recorded`` is unknown
    from_note: str | None = None  # NOTE_ file this task came out of


def render_todo(todo: Todo) -> str:
    front = render_front_matter(
        {
            "type": "todo",
            "source": SOURCE,
            "recorded": todo.recorded,
            "received": todo.received if todo.recorded is None else None,
            "audio": todo.audio,
            "project": todo.project,
            "due": todo.due,
            "from_note": todo.from_note,
        }
    )
    quote = todo.transcript.strip().replace("\n", " ")
    return f'{front}\n# {todo.title.strip()}\n\n> Transcript: "{quote}"\n'


def write_todo(tasks_dir: Path, todo: Todo) -> Path:
    path = tasks_dir / f"{todo.stem}.md"
    write_atomic(path, render_todo(todo))
    return path


@dataclass
class Note:
    """A personal note (a solo long recording), written as ``NOTE_<stamp>.md``."""

    stem: str  # e.g. "NOTE_20261201_100000"
    summary: str
    transcript: str
    recorded: datetime | None
    audio: str
    classified_by: str  # "intro" or "speakers"
    topic: str | None = None
    duration_min: int | None = None
    task_files: list[tuple[str, str]] = field(default_factory=list)  # (title, file name)


def render_note(note: Note) -> str:
    front = render_front_matter(
        {
            "type": "note",
            "source": SOURCE,
            "recorded": note.recorded,
            "duration_min": note.duration_min,
            "audio": note.audio,
            "project": note.topic,
            "classified_by": note.classified_by,
        }
    )
    parts = [front, f"# Note{': ' + note.topic if note.topic else ''}\n", note.summary.strip() + "\n"]
    if note.task_files:
        parts.append("## Tasks\n")
        parts.append("\n".join(f"- [{title}]({name})" for title, name in note.task_files) + "\n")
    parts.append("## Transcript\n")
    parts.append(note.transcript.strip() + "\n")
    return "\n".join(parts)


def write_note(tasks_dir: Path, note: Note) -> Path:
    path = tasks_dir / f"{note.stem}.md"
    write_atomic(path, render_note(note))
    return path
