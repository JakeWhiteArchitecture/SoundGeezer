"""Shared test helpers: a throwaway server with its own temp folders."""

import hashlib

import pytest
from fastapi.testclient import TestClient

from soundgeezer_server.app import create_app
from soundgeezer_server.config import Settings

TOKEN = "test-token"


@pytest.fixture
def settings(tmp_path):
    return Settings(_env_file=None, token=TOKEN, data_dir=tmp_path / "data")


@pytest.fixture
def client(settings):
    with TestClient(create_app(settings)) as test_client:
        yield test_client


def upload_headers(filename: str, data: bytes, token: str = TOKEN, sha256: str | None = None) -> dict:
    kind = "todo" if filename.startswith("TODO") else "meeting"
    return {
        "Authorization": f"Bearer {token}",
        "X-Filename": filename,
        "X-SHA256": sha256 or hashlib.sha256(data).hexdigest(),
        "X-Recorded-Type": kind,
    }
