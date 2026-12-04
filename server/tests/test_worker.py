"""The inbox worker, using pretend engines (requirements 8.3, 8.6)."""

from datetime import date, datetime

from soundgeezer_server import review
from soundgeezer_server.engines import ExtractedTask, Segment, Transcript
from soundgeezer_server.markdown import parse_front_matter
from soundgeezer_server.worker import Worker


class FakeTranscriber:
    def __init__(self, text, speakers=1):
        self.text, self.speakers = text, speakers

    def transcribe(self, audio):
        return Transcript(text=self.text, duration_s=120)


class FakeDiariser:
    def __init__(self, speakers):
        self.speakers = speakers

    def label_speakers(self, audio, transcript):
        transcript.segments = [Segment(f"Speaker {n + 1}", "words") for n in range(self.speakers)]
        return transcript


class FakeExtractor:
    def __init__(self, tasks):
        self.tasks = tasks

    def one_task(self, transcript, today):
        return self.tasks[0]

    def all_tasks(self, transcript, today, default_project):
        return self.tasks

    def summarise(self, transcript):
        return "A short summary."


def _worker(settings, text, speakers, tasks):
    settings.make_folders()
    return Worker(settings, FakeTranscriber(text), FakeDiariser(speakers), FakeExtractor(tasks))


def _drop(settings, name):
    path = settings.inbox_dir / name
    path.write_bytes(b"pretend audio")
    return path


def test_todo_becomes_markdown_and_audio_moves_to_processed(settings):
    task = ExtractedTask("Chase the engineer", project="Example House", due=date(2026, 12, 5))
    worker = _worker(settings, "Remind me to chase the engineer by Friday.", 1, [task])
    _drop(settings, "TODO_20261201_143210.wav")

    assert worker.run_once() == 1

    front, body = parse_front_matter((settings.tasks_path / "TODO_20261201_143210.md").read_text())
    assert front["due"] == "2026-12-05" and front["project"] == "Example House"
    assert "# Chase the engineer" in body
    assert (settings.processed_dir / "TODO_20261201_143210.wav").exists()
    assert list(settings.inbox_dir.glob("*.wav")) == []


def test_solo_recording_makes_one_note_and_a_todo_per_task(settings):
    tasks = [ExtractedTask("Order bricks"), ExtractedTask("Ring Sarah"), ExtractedTask("Book skip")]
    worker = _worker(settings, "Right. Order bricks, ring Sarah, book a skip.", 1, tasks)
    _drop(settings, "MEET_20261201_100000.wav")

    worker.run_once()

    names = sorted(p.name for p in settings.tasks_path.glob("*.md"))
    assert names == [
        "NOTE_20261201_100000.md",
        "TODO_20261201_100000_01.md",
        "TODO_20261201_100000_02.md",
        "TODO_20261201_100000_03.md",
    ]
    front, _ = parse_front_matter((settings.tasks_path / names[1]).read_text())
    assert front["from_note"] == "NOTE_20261201_100000.md"
    note_front, note_body = parse_front_matter((settings.tasks_path / names[0]).read_text())
    assert note_front["classified_by"] == "speakers"
    assert "[Ring Sarah](TODO_20261201_100000_02.md)" in note_body
    assert review.list_drafts(settings.review_dir) == []  # no review questions


def test_note_with_no_tasks_writes_only_the_note(settings):
    worker = _worker(settings, "Notes, home. Just thinking out loud.", 1, [])
    _drop(settings, "MEET_20261201_100000.wav")
    worker.run_once()
    assert [p.name for p in settings.tasks_path.glob("*.md")] == ["NOTE_20261201_100000.md"]


def test_note_topic_becomes_the_default_project(settings):
    worker = _worker(settings, "Notes, Example House. Order bricks.", 2, [ExtractedTask("Order bricks")])
    _drop(settings, "MEET_20261201_100000.wav")
    worker.run_once()
    front, _ = parse_front_matter((settings.tasks_path / "TODO_20261201_100000_01.md").read_text())
    assert front["project"] == "Example House"


def test_meeting_goes_to_review_and_nothing_reaches_tasks(settings):
    worker = _worker(settings, "Morning Ben. Morning Jake.", 2, [])
    _drop(settings, "MEET_20261201_100000.wav")

    worker.run_once()

    assert list(settings.tasks_path.glob("*.md")) == []
    drafts = review.list_drafts(settings.review_dir)
    assert [d.stem for d in drafts] == ["MEET_20261201_100000"]
    assert drafts[0].status == review.AWAITING_DRAFT
    assert drafts[0].front["classified_by"] == "speakers"


def test_review_finalise_is_the_only_way_into_tasks(settings):
    settings.make_folders()
    review.save_draft(settings.review_dir, "MEET_x", {"type": "meeting"}, "draft", review.AWAITING_REVIEW)
    drafts = review.list_drafts(settings.review_dir, review.AWAITING_REVIEW)
    assert not drafts[0].needs_reminder(datetime.now())
    assert drafts[0].needs_reminder(datetime.now() + review.REMIND_AFTER)

    review.finalise(settings.review_dir, settings.tasks_path, "MEET_x", {"type": "meeting"}, "# Meeting minutes")

    front, _ = parse_front_matter((settings.tasks_path / "MEET_x.md").read_text())
    assert front["status"] == "final"
    assert review.list_drafts(settings.review_dir) == []


def test_when_engines_are_missing_the_audio_stays_in_inbox(settings):
    settings.make_folders()
    worker = Worker(settings)  # nothing connected yet
    _drop(settings, "TODO_20261201_143210.wav")

    assert worker.run_once() == 0
    assert (settings.inbox_dir / "TODO_20261201_143210.wav").exists()
    assert list(settings.tasks_path.glob("*.md")) == []
