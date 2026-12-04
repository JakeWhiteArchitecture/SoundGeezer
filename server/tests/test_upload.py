"""The upload endpoint (requirements 8.2, acceptance tests 1-3)."""

import hashlib

from conftest import upload_headers

NAME = "TODO_20261201_143210.wav"
AUDIO = b"RIFF" + bytes(range(256)) * 400  # ~100 KB of pretend audio


def test_good_upload_is_stored_and_hash_returned(client, settings):
    reply = client.post("/upload", content=AUDIO, headers=upload_headers(NAME, AUDIO))

    assert reply.status_code == 200
    assert reply.json() == {"status": "stored", "sha256": hashlib.sha256(AUDIO).hexdigest()}
    assert (settings.inbox_dir / NAME).read_bytes() == AUDIO
    assert list(settings.partial_dir.iterdir()) == []


def test_wrong_token_is_refused(client, settings):
    reply = client.post("/upload", content=AUDIO, headers=upload_headers(NAME, AUDIO, token="nope"))

    assert reply.status_code == 401
    assert not (settings.inbox_dir / NAME).exists()


def test_missing_token_is_refused(client):
    headers = upload_headers(NAME, AUDIO)
    del headers["Authorization"]
    assert client.post("/upload", content=AUDIO, headers=headers).status_code == 401


def test_hash_mismatch_gives_422_and_keeps_nothing(client, settings):
    wrong = "0" * 64
    reply = client.post("/upload", content=AUDIO, headers=upload_headers(NAME, AUDIO, sha256=wrong))

    assert reply.status_code == 422
    body = reply.json()
    assert body["status"] != "stored"
    assert body["client_sha256"] == wrong
    assert body["sha256"] == hashlib.sha256(AUDIO).hexdigest()
    assert not (settings.inbox_dir / NAME).exists()
    assert list(settings.partial_dir.iterdir()) == []


def test_repeat_upload_is_safe_and_makes_no_duplicate(client, settings):
    first = client.post("/upload", content=AUDIO, headers=upload_headers(NAME, AUDIO))
    again = client.post("/upload", content=AUDIO, headers=upload_headers(NAME, AUDIO))

    assert first.json() == again.json()
    assert again.status_code == 200
    assert [p.name for p in settings.inbox_dir.glob("*.wav")] == [NAME]


def test_repeat_upload_is_still_safe_after_processing_moved_the_file(client, settings):
    client.post("/upload", content=AUDIO, headers=upload_headers(NAME, AUDIO))
    (settings.inbox_dir / NAME).rename(settings.processed_dir / NAME)

    again = client.post("/upload", content=AUDIO, headers=upload_headers(NAME, AUDIO))

    assert again.status_code == 200
    assert not (settings.inbox_dir / NAME).exists()  # not queued for processing twice


def test_same_name_with_different_audio_never_overwrites(client, settings):
    other = AUDIO + b"extra"
    client.post("/upload", content=AUDIO, headers=upload_headers(NAME, AUDIO))
    reply = client.post("/upload", content=other, headers=upload_headers(NAME, other))

    assert reply.status_code == 409
    assert reply.json()["status"] != "stored"
    assert (settings.inbox_dir / NAME).read_bytes() == AUDIO


def test_bad_file_names_are_refused(client, settings):
    for bad in ["../../etc/passwd", "notes.wav", "TODO_20261201_143210.mp3", "TODO_20261301_000000.wav", ""]:
        reply = client.post("/upload", content=AUDIO, headers=upload_headers(bad, AUDIO))
        assert reply.status_code == 400, bad
    assert list(settings.inbox_dir.glob("*.wav")) == []


def test_noclock_names_are_accepted(client, settings):
    name = "TODO_NOCLOCK_12_48211.wav"
    reply = client.post("/upload", content=AUDIO, headers=upload_headers(name, AUDIO))
    assert reply.status_code == 200
    assert (settings.inbox_dir / name).exists()


def test_type_header_must_match_the_name(client):
    headers = upload_headers(NAME, AUDIO)
    headers["X-Recorded-Type"] = "meeting"
    assert client.post("/upload", content=AUDIO, headers=headers).status_code == 400


def test_health_needs_no_token(client):
    assert client.get("/health").json()["status"] == "ok"
