"""Server settings.

Every setting can be given in a ``.env`` file or as an environment variable
with the prefix ``SOUNDGEEZER_``.  See ``.env.example`` for the full list.
"""

from __future__ import annotations

from functools import lru_cache
from pathlib import Path

from pydantic_settings import BaseSettings, SettingsConfigDict


class Settings(BaseSettings):
    model_config = SettingsConfigDict(
        env_prefix="SOUNDGEEZER_",
        env_file=".env",
        extra="ignore",
    )

    # --- the basics ---
    token: str = ""  # must match the recorder's config.json
    data_dir: Path = Path("./data")
    tasks_dir: Path | None = None  # default: <data_dir>/tasks
    host: str = "0.0.0.0"
    port: int = 8765

    # --- housekeeping ---
    audio_retention_days: int = 30
    timezone: str = "Europe/London"
    due_time_default: str = "17:00"  # when a date-only deadline counts as passed

    # --- phase 3: processing ---
    worker_enabled: bool = False
    llm_endpoint: str = "http://127.0.0.1:11434/v1"
    llm_model: str = ""
    confirm_after_transcribe: bool = False  # not built yet (v1 = off)

    # --- optional: CalDAV phone reminders (requirements 8.7) ---
    caldav_enabled: bool = False
    caldav_url: str = ""
    caldav_username: str = ""
    caldav_password: str = ""
    caldav_calendar: str = "SoundGeezer"

    # ---- folders (worked out from data_dir) ----

    @property
    def inbox_dir(self) -> Path:
        """Uploaded audio waiting to be processed."""
        return self.data_dir / "inbox"

    @property
    def partial_dir(self) -> Path:
        """Uploads that are still arriving."""
        return self.inbox_dir / ".partial"

    @property
    def processed_dir(self) -> Path:
        """Audio that has been turned into markdown (kept 30 days)."""
        return self.data_dir / "processed"

    @property
    def review_dir(self) -> Path:
        """Draft meeting minutes waiting for Jake's answers (never auto-final)."""
        return self.data_dir / "review"

    @property
    def tasks_path(self) -> Path:
        """Finished markdown.  Syncthing sends this folder to the daily driver."""
        return self.tasks_dir or (self.data_dir / "tasks")

    @property
    def ledger_path(self) -> Path:
        """One line per accepted upload: name, hash, time received."""
        return self.data_dir / "received.jsonl"

    def make_folders(self) -> None:
        for folder in (
            self.inbox_dir,
            self.partial_dir,
            self.processed_dir,
            self.review_dir,
            self.tasks_path,
        ):
            folder.mkdir(parents=True, exist_ok=True)


@lru_cache
def get_settings() -> Settings:
    """Load the settings once and reuse them."""
    return Settings()
