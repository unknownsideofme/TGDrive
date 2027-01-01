"""Telethon MTProto adapter implementing StorageGateway."""

from __future__ import annotations

import os
import tempfile
from typing import Any

from telethon.errors import (
    AuthKeyUnregisteredError,
    FileReferenceExpiredError,
    FloodWaitError,
    UnauthorizedError,
)
from telethon.tl.types import DocumentAttributeFilename

from .errors import (
    AuthRequiredError,
    InvalidRequestError,
    NetworkFailureError,
    RateLimitedError,
    RemoteNotFoundError,
)
from .storage_gateway import RemoteFileInfo


def _parse_int_id(raw: str, field_name: str) -> int:
    try:
        return int(raw)
    except ValueError as exc:
        raise InvalidRequestError(f"Invalid integer {field_name}: {raw!r}") from exc


def _extract_file_info(chat_id: str, message: Any) -> RemoteFileInfo:
    doc = getattr(message, "document", None)
    if doc is None:
        raise RemoteNotFoundError(f"Message {message.id} has no downloadable document")
    uploaded_at = int(message.date.timestamp()) if getattr(message, "date", None) else 0
    doc_id = str(doc.id) if getattr(doc, "id", None) is not None else None
    size = int(getattr(doc, "size", 0))
    return RemoteFileInfo(
        chat_id=chat_id,
        message_id=str(message.id),
        document_id=doc_id,
        size_bytes=size,
        uploaded_at=uploaded_at,
    )


class TelethonGateway:
    def __init__(self, client: Any, storage_channel: str) -> None:
        self._client = client
        self._storage_channel = storage_channel
        self._entity: Any = None

    async def _resolve_channel(self) -> Any:
        if self._entity is not None:
            return self._entity
        target: int | str = self._storage_channel
        if self._storage_channel.lstrip("-").isdigit():
            target = int(self._storage_channel)
        try:
            self._entity = await self._client.get_entity(target)
        except (AuthKeyUnregisteredError, UnauthorizedError) as exc:
            raise AuthRequiredError("Telegram authentication required") from exc
        except FloodWaitError as exc:
            raise RateLimitedError(f"Telegram rate limit: retry after {exc.seconds}s", retry_after_seconds=max(0, int(exc.seconds))) from exc
        except OSError as exc:
            raise NetworkFailureError(f"Network error resolving channel: {exc}") from exc
        return self._entity

    def _allowed_chat_ids(self, entity: Any) -> set[str]:
        raw_id = str(entity.id)
        return {raw_id, f"-{raw_id}", f"-100{raw_id}", self._storage_channel}

    async def _fetch_message(self, chat_id: str, message_id: str) -> tuple[Any, Any]:
        msg_id = _parse_int_id(message_id, "message_id")
        entity = await self._resolve_channel()
        if chat_id and chat_id not in self._allowed_chat_ids(entity):
            raise InvalidRequestError("chat_id does not match configured storage channel")
        message = await self._client.get_messages(entity, ids=msg_id)
        if message is None or getattr(message, "media", None) is None:
            raise RemoteNotFoundError(f"Remote message not found: {message_id}")
        return entity, message

    async def upload(self, local_path: str, filename: str) -> RemoteFileInfo:
        if not os.path.isabs(local_path):
            raise InvalidRequestError("local_path must be an absolute path")
        if os.path.islink(local_path) or not os.path.isfile(local_path):
            raise InvalidRequestError(f"Local file does not exist or is a symlink: {local_path}")
        entity = await self._resolve_channel()
        send_kwargs: dict[str, Any] = {
            "force_document": True,
            "attributes": [DocumentAttributeFilename(os.path.basename(filename))],
        }
        if os.path.getsize(local_path) >= 10 * 1024 * 1024:
            send_kwargs["part_size_kb"] = 512
        try:
            message = await self._client.send_file(entity, local_path, **send_kwargs)
        except (AuthKeyUnregisteredError, UnauthorizedError) as exc:
            raise AuthRequiredError("Telegram authentication required") from exc
        except FloodWaitError as exc:
            raise RateLimitedError(f"Telegram rate limit: retry after {exc.seconds}s", retry_after_seconds=max(0, int(exc.seconds))) from exc
        except OSError as exc:
            raise NetworkFailureError(f"Upload network error: {exc}") from exc
        return _extract_file_info(str(entity.id), message)

    async def download(self, chat_id: str, message_id: str, destination_path: str) -> int:
        if not os.path.isabs(destination_path):
            raise InvalidRequestError("destination_path must be an absolute path")
        if os.path.islink(destination_path) or os.path.isdir(destination_path):
            raise InvalidRequestError("destination_path must not be a symlink or directory")

        dest_dir = os.path.dirname(destination_path) or "."
        os.makedirs(dest_dir, mode=0o700, exist_ok=True)
        fd, temp_path = tempfile.mkstemp(prefix=".tgdrive-dl-", dir=dest_dir)
        os.close(fd)

        try:
            for attempt in range(2):
                _, message = await self._fetch_message(chat_id, message_id)
                try:
                    downloaded = await self._client.download_media(message, file=temp_path)
                    if downloaded is None:
                        raise RemoteNotFoundError(f"Telegram download returned no data: {message_id}")
                    break
                except FileReferenceExpiredError:
                    if attempt == 1:
                        raise
            size = os.path.getsize(temp_path)
            os.chmod(temp_path, 0o600)
            os.replace(temp_path, destination_path)
            return size
        except (AuthKeyUnregisteredError, UnauthorizedError) as exc:
            raise AuthRequiredError("Telegram authentication required") from exc
        except FloodWaitError as exc:
            raise RateLimitedError(f"Telegram rate limit: retry after {exc.seconds}s", retry_after_seconds=max(0, int(exc.seconds))) from exc
        except OSError as exc:
            raise NetworkFailureError(f"Download network error: {exc}") from exc
        finally:
            if os.path.exists(temp_path):
                os.unlink(temp_path)

    async def get_metadata(self, chat_id: str, message_id: str) -> RemoteFileInfo:
        try:
            entity, message = await self._fetch_message(chat_id, message_id)
        except (AuthKeyUnregisteredError, UnauthorizedError) as exc:
            raise AuthRequiredError("Telegram authentication required") from exc
        except FloodWaitError as exc:
            raise RateLimitedError(f"Telegram rate limit: retry after {exc.seconds}s", retry_after_seconds=max(0, int(exc.seconds))) from exc
        except OSError as exc:
            raise NetworkFailureError(f"Metadata network error: {exc}") from exc
        return _extract_file_info(str(entity.id), message)

    async def exists(self, chat_id: str, message_id: str) -> bool:
        try:
            await self.get_metadata(chat_id, message_id)
            return True
        except RemoteNotFoundError:
            return False

    async def delete(self, chat_id: str, message_id: str) -> bool:
        try:
            entity, message = await self._fetch_message(chat_id, message_id)
            await self._client.delete_messages(entity, [message.id], revoke=True)
            return True
        except RemoteNotFoundError:
            return False
        except (AuthKeyUnregisteredError, UnauthorizedError) as exc:
            raise AuthRequiredError("Telegram authentication required") from exc
        except FloodWaitError as exc:
            raise RateLimitedError(f"Telegram rate limit: retry after {exc.seconds}s", retry_after_seconds=max(0, int(exc.seconds))) from exc
        except OSError as exc:
            raise NetworkFailureError(f"Delete network error: {exc}") from exc
