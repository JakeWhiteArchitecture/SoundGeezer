"""The ``review/`` folder: meetings waiting for Jake (requirements 8.6).

This is the file-level half of the Tron integration.  Tron (the assistant on
the Jetson) does the talking; these functions are what it calls.

A meeting moves through three stages, shown by ``status:`` in its front matter:

    awaiting_draft    the worker has saved the transcript; minutes not drafted yet
    awaiting_review   Tron has drafted minutes + flagged pairs; waiting for Jake
    final             Jake has answered everything -> written to tasks/

HARD RULE: nothing in here ever writes to tasks/ except ``finalise``, and Tron
must only call that after Jake has answered every checkpoint.  Drafts never
finalise on their own, however old they get.
"""

from __future__ import annotations

from dataclasses import dataclass
from datetime import datetime, timedelta
from pathlib import Path

from .markdown import parse_front_matter, render_front_matter, write_atomic

AWAITING_DRAFT = "awaiting_draft"
AWAITING_REVIEW = "awaiting_review"
FINAL = "final"

REMIND_AFTER = timedelta(days=3)  # then Tron reminds once a day


@dataclass(frozen=True)
class Draft:
    stem: str  # e.g. "MEET_20261201_100000"
    path: Path
    status: str
    front: dict[str, str]
    body: str
    waiting_since: datetime

    def needs_reminder(self, now: datetime) -> bool:
        return self.status == AWAITING_REVIEW and now - self.waiting_since >= REMIND_AFTER


def save_draft(review_dir: Path, stem: str, front: dict, body: str, status: str) -> Path:
    """Save (or replace) a meeting draft in review/."""
    if status not in (AWAITING_DRAFT, AWAITING_REVIEW):
        raise ValueError("drafts in review/ can only be awaiting_draft or awaiting_review")
    front = {**front, "status": status}
    path = review_dir / f"{stem}.md"
    write_atomic(path, render_front_matter(front) + "\n" + body.strip() + "\n")
    return path


def list_drafts(review_dir: Path, status: str | None = None) -> list[Draft]:
    """Everything waiting in review/, oldest first ("anything to review?")."""
    drafts: list[Draft] = []
    for path in sorted(review_dir.glob("MEET_*.md")):
        front, body = parse_front_matter(path.read_text(encoding="utf-8"))
        if status is not None and front.get("status") != status:
            continue
        drafts.append(
            Draft(
                stem=path.stem,
                path=path,
                status=front.get("status", ""),
                front=front,
                body=body,
                waiting_since=datetime.fromtimestamp(path.stat().st_mtime),
            )
        )
    drafts.sort(key=lambda draft: draft.waiting_since)
    return drafts


def finalise(review_dir: Path, tasks_dir: Path, stem: str, front: dict, final_body: str) -> Path:
    """Write the reviewed minutes to tasks/ and remove the draft.

    Only call this after Jake has answered every checkpoint question.
    ``final_body`` must already have all flags and analysis notes removed.
    """
    draft_path = review_dir / f"{stem}.md"
    if not draft_path.exists():
        raise FileNotFoundError(f"no draft called {stem} in review/")
    front = {**front, "status": FINAL}
    final_path = tasks_dir / f"{stem}.md"
    write_atomic(final_path, render_front_matter(front) + "\n" + final_body.strip() + "\n")
    draft_path.unlink()
    return final_path
