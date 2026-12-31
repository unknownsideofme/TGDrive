"""Storage gateway contract decoupling IPC server from Telethon."""

from __future__ import annotations

from dataclasses import dataclass
from typing import Protocol


@dataclass(frozen=True)
class RemoteFileInfo:
    chat_id: str
    message_id: str
    document_id: str | None
    size_bytes: int
    uploaded_at: int


class StorageGateway(Protocol):
    async def upload(self, local_path: str, filename: str) -> RemoteFileInfo: ...

    async def download(self, chat_id: str, message_id: str, destination_path: str) -> int: ...

    async def get_metadata(self, chat_id: str, message_id: str) -> RemoteFileInfo: ...

    async def exists(self, chat_id: str, message_id: str) -> bool: ...
