"""Names, long-recording classification and markdown layout."""

from datetime import date, datetime

from soundgeezer_server.caldav_push import build_vtodo, uid_for
from soundgeezer_server.classify import MEETING, NOTE, classify_long_recording
from soundgeezer_server.markdown import Todo, parse_front_matter, render_todo, write_atomic
from soundgeezer_server.names import parse_recording_name


def test_recording_names():
    todo = parse_recording_name("TODO_20261201_143210.wav")
    assert todo.kind == "TODO" and todo.recorded == datetime(2026, 12, 1, 14, 32, 10)
    assert todo.stem == "TODO_20261201_143210" and todo.recorded_type == "todo"

    meet = parse_recording_name("MEET_20261201_100000.wav")
    assert meet.recorded_type == "meeting"

    noclock = parse_recording_name("MEET_NOCLOCK_3_91234.wav")
    assert noclock.recorded is None and not noclock.has_clock

    assert parse_recording_name("TODO_20261201_143210.wav/../x") is None
    assert parse_recording_name("todo_20261201_143210.wav") is None


# --- requirements 8.3, acceptance tests 16-18 ---

def test_intro_meeting_overrides_single_speaker():
    verdict = classify_long_recording("Meeting with Ben about the steel.", speaker_count=1)
    assert (verdict.kind, verdict.classified_by) == (MEETING, "intro")


def test_site_meeting_intro():
    verdict = classify_long_recording("Um, site meeting, Example House, with Ben.", speaker_count=3)
    assert (verdict.kind, verdict.classified_by) == (MEETING, "intro")


def test_intro_notes_overrides_two_speakers_and_gives_topic():
    verdict = classify_long_recording("Notes, Example House. Chase the engineer.", speaker_count=2)
    assert (verdict.kind, verdict.classified_by, verdict.topic) == (NOTE, "intro", "Example House")


def test_to_dos_intro_spellings():
    for start in ["To-dos. Buy screws.", "To dos, home. Fix tap.", "Todos: ring Sarah."]:
        assert classify_long_recording(start, 1).kind == NOTE, start


def test_no_intro_falls_back_to_speaker_count():
    solo = classify_long_recording("Right I need to order the bricks.", speaker_count=1)
    group = classify_long_recording("Morning Ben. Morning Jake.", speaker_count=2)
    assert (solo.kind, solo.classified_by) == (NOTE, "speakers")
    assert (group.kind, group.classified_by) == (MEETING, "speakers")


def test_notebook_is_not_a_note_intro():
    assert classify_long_recording("Notebooks are on the desk.", 2).classified_by == "speakers"


# --- requirements 8.4 ---

def test_todo_markdown_matches_the_spec_layout():
    todo = Todo(
        stem="TODO_20261201_143210",
        title="Chase structural engineer about the steel beam calcs",
        transcript="Remind me to chase the structural engineer by Friday.",
        recorded=datetime(2026, 12, 1, 14, 32, 10),
        audio="TODO_20261201_143210.wav",
        project="Example House",
        due=date(2026, 12, 5),
    )
    text = render_todo(todo)
    front, body = parse_front_matter(text)

    assert front == {
        "type": "todo",
        "source": "soundgeezer",
        "recorded": "2026-12-01T14:32:10",
        "audio": "TODO_20261201_143210.wav",
        "project": "Example House",
        "due": "2026-12-05",
    }
    assert "# Chase structural engineer about the steel beam calcs" in body
    assert '> Transcript: "Remind me to chase' in body


def test_write_atomic_leaves_no_temp_files(tmp_path):
    write_atomic(tmp_path / "a.md", "hello")
    write_atomic(tmp_path / "a.md", "hello again")
    assert [p.name for p in tmp_path.iterdir()] == ["a.md"]
    assert (tmp_path / "a.md").read_text() == "hello again"


# --- requirements 8.7 ---

def _todo(due):
    return Todo("TODO_x", "Ring Sarah", "ring sarah", None, "TODO_x.wav", due=due)


def test_vtodo_only_for_todos_with_a_due_date():
    assert build_vtodo(_todo(None)) is None
    ical = build_vtodo(_todo(date(2026, 12, 4)))
    assert "DUE;VALUE=DATE:20261204" in ical
    assert "TRIGGER;VALUE=DATE-TIME:20261204T090000" in ical
    assert "SUMMARY:Ring Sarah" in ical


def test_vtodo_uid_is_stable_so_reprocessing_does_not_duplicate():
    assert uid_for("TODO_x.wav") == uid_for("TODO_x.wav")
    assert uid_for("TODO_x.wav") != uid_for("TODO_y.wav")
