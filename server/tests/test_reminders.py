"""Deadline reminders for the recorder (requirements 8.9)."""

from conftest import TOKEN

AUTH = {"Authorization": f"Bearer {TOKEN}"}


def _write(settings, name, front, title="Do the thing"):
    lines = "\n".join(f"{k}: {v}" for k, v in front.items())
    (settings.tasks_path / name).write_text(f"---\n{lines}\n---\n\n# {title}\n")


def test_only_open_todos_with_a_due_date_are_listed(client, settings):
    _write(settings, "TODO_a.md", {"type": "todo", "due": "2026-12-05", "project": "Example House"}, "Chase engineer")
    _write(settings, "TODO_b.md", {"type": "todo"})  # no deadline
    _write(settings, "TODO_c.md", {"type": "todo", "due": "2026-12-01", "status": "done"})
    _write(settings, "TODO_d.md", {"type": "todo", "due": "2026-12-02", "done": "true"})
    _write(settings, "MEET_e.md", {"type": "meeting", "due": "2026-12-01"})
    _write(settings, "TODO_f.md", {"type": "todo", "due": "2026-12-03T14:30:00"}, "Ring Sarah")

    reply = client.get("/reminders", headers=AUTH).json()

    assert [r["id"] for r in reply["reminders"]] == ["TODO_f", "TODO_a"]  # soonest first
    timed, dated = reply["reminders"]
    assert timed["due"] == "2026-12-03T14:30:00" and timed["all_day"] is False
    assert dated["due"] == "2026-12-05T17:00:00" and dated["all_day"] is True
    assert dated["title"] == "Chase engineer" and dated["project"] == "Example House"
    assert dated["due_unix"] == 1796490000  # 17:00 GMT on 5 Dec 2026


def test_removing_the_file_clears_the_reminder(client, settings):
    _write(settings, "TODO_a.md", {"type": "todo", "due": "2026-12-05"})
    assert len(client.get("/reminders", headers=AUTH).json()["reminders"]) == 1

    (settings.tasks_path / "TODO_a.md").unlink()
    assert client.get("/reminders", headers=AUTH).json()["reminders"] == []


def test_reminders_need_the_token(client):
    assert client.get("/reminders").status_code == 401
