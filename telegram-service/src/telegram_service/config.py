"""Environment-driven configuration (never stores secrets in source code)."""

from __future__ import annotations

import os
from dataclasses import dataclass


@dataclass(frozen=True)
class ServiceConfig:
    api_id: int
    api_hash: str
    session_path: str
    storage_channel: str
    socket_path: str

    @classmethod
    def from_env(cls) -> ServiceConfig:
        raw_api_id = os.environ.get("TG_API_ID", "").strip()
        api_hash = os.environ.get("TG_API_HASH", "").strip()
        session_path = os.environ.get(
            "TG_SESSION_PATH",
            os.path.expanduser("~/.telegram_drive/telegram.session"),
        ).strip()
        storage_channel = os.environ.get("TG_STORAGE_CHANNEL", "").strip()
        socket_path = os.environ.get(
            "TG_SOCKET_PATH",
            os.path.expanduser("~/.telegram_drive/telegram_service.sock"),
        ).strip()

        if not raw_api_id.isdigit():
            raise ValueError("TG_API_ID must be set to a numeric Telegram API ID")
        if not api_hash:
            raise ValueError("TG_API_HASH must be set")
        if not storage_channel:
            raise ValueError("TG_STORAGE_CHANNEL must be set (channel ID or username)")
        if len(socket_path.encode("utf-8")) >= 104:
            raise ValueError("TG_SOCKET_PATH exceeds macOS AF_UNIX 104-byte limit")

        return cls(
            api_id=int(raw_api_id),
            api_hash=api_hash,
            session_path=session_path,
            storage_channel=storage_channel,
            socket_path=socket_path,
        )
