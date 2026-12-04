"""The web server the recorder talks to.

    POST /upload      receive one recording            (requirements 8.2)
    GET  /reminders   open to-dos that have a deadline (requirements 8.9)
    GET  /health      "are you there?" - no token needed
"""

from __future__ import annotations

import hmac
import logging
import threading
from contextlib import asynccontextmanager
from datetime import datetime
from zoneinfo import ZoneInfo

from fastapi import Depends, FastAPI, Header, HTTPException, Request
from fastapi.responses import JSONResponse

from . import __version__
from .config import Settings, get_settings
from .names import parse_recording_name
from .reminders import open_reminders, reminders_as_dicts
from .uploads import HashMismatch, NameConflict, store_upload

log = logging.getLogger("soundgeezer")


def create_app(settings: Settings | None = None) -> FastAPI:
    settings = settings or get_settings()

    @asynccontextmanager
    async def lifespan(app: FastAPI):
        if not settings.token or settings.token == "change-me":
            raise RuntimeError("Set SOUNDGEEZER_TOKEN in .env before starting the server.")
        settings.make_folders()

        # Uploads cut off by a restart leave bits behind.  They are only OUR
        # half-copies (the recorder still has the real file), so clear them.
        for leftover in settings.partial_dir.iterdir():
            leftover.unlink(missing_ok=True)

        if settings.confirm_after_transcribe:
            log.warning("CONFIRM_AFTER_TRANSCRIBE is not built yet - carrying on as if it were off.")

        if settings.worker_enabled:
            from .worker import Worker

            thread = threading.Thread(target=Worker(settings).run_forever, daemon=True)
            thread.start()
            log.info("inbox worker started")
        yield

    app = FastAPI(title="SoundGeezer server", version=__version__, lifespan=lifespan)

    def check_token(authorization: str = Header(default="")) -> None:
        """Every request must carry  Authorization: Bearer <token>."""
        scheme, _, given = authorization.partition(" ")
        correct = hmac.compare_digest(given.strip().encode(), settings.token.encode())
        if scheme.lower() != "bearer" or not correct:
            raise HTTPException(status_code=401, detail="wrong or missing token")

    @app.get("/health")
    def health() -> dict:
        return {"status": "ok", "version": __version__}

    @app.post("/upload", dependencies=[Depends(check_token)])
    async def upload(
        request: Request,
        x_filename: str = Header(default=""),
        x_sha256: str = Header(default=""),
        x_recorded_type: str = Header(default=""),
    ):
        name = parse_recording_name(x_filename)
        if name is None:
            raise HTTPException(status_code=400, detail="X-Filename is not a recorder file name")
        if len(x_sha256.strip()) != 64:
            raise HTTPException(status_code=400, detail="X-SHA256 must be a 64-character hash")
        if x_recorded_type and x_recorded_type.lower() != name.recorded_type:
            raise HTTPException(status_code=400, detail="X-Recorded-Type does not match the file name")

        try:
            stored = await store_upload(settings, name, x_sha256, request.stream())
        except HashMismatch as problem:
            log.warning("hash mismatch for %s", name.filename)
            return JSONResponse(
                status_code=422,
                content={
                    "status": "hash_mismatch",
                    "client_sha256": problem.client_sha256,
                    "sha256": problem.server_sha256,
                },
            )
        except NameConflict as problem:
            log.error("refused %s: a different file with that name is already stored", name.filename)
            return JSONResponse(
                status_code=409,
                content={
                    "status": "name_conflict",
                    "existing_sha256": problem.existing_sha256,
                    "sha256": problem.server_sha256,
                },
            )

        log.info("%s %s", "already had" if stored.already_had_it else "stored", name.filename)
        return {"status": "stored", "sha256": stored.sha256}

    @app.get("/reminders", dependencies=[Depends(check_token)])
    def reminders() -> dict:
        now = datetime.now(ZoneInfo(settings.timezone))
        found = open_reminders(settings.tasks_path, settings.timezone, settings.due_time_default)
        return {
            "server_time": now.replace(tzinfo=None).isoformat(timespec="seconds"),
            "server_unix": int(now.timestamp()),
            "reminders": reminders_as_dicts(found),
        }

    return app
