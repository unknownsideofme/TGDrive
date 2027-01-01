import asyncio
from datetime import datetime, timezone
from pathlib import Path
from types import SimpleNamespace

import pytest
from telethon.errors import FileReferenceExpiredError

from telegram_service.errors import InvalidRequestError, RemoteNotFoundError
from telegram_service.telethon_gateway import TelethonGateway


class FakeDocument:
    def __init__(self, doc_id: int, size: int) -> None:
        self.id = doc_id
        self.size = size


class FakeMessage:
    def __init__(self, msg_id: int, doc_id: int, data: bytes) -> None:
        self.id = msg_id
        self.document = FakeDocument(doc_id, len(data))
        self.media = self.document
        self.date = datetime(2026, 1, 1, tzinfo=timezone.utc)
        self._data = data


class FakeTelethonClient:
    def __init__(self, *, expire_first_download: bool = False) -> None:
        self.messages: dict[int, FakeMessage] = {}
        self.expire_first_download = expire_first_download
        self.download_attempts = 0
        self.fetch_count = 0

    async def get_entity(self, target: str) -> SimpleNamespace:
        return SimpleNamespace(id=-100123456)

    async def send_file(self, entity: SimpleNamespace, file: str, *, force_document: bool, attributes: list) -> FakeMessage:
        assert force_document is True
        data = Path(file).read_bytes()
        msg = FakeMessage(42, 999, data)
        self.messages[42] = msg
        return msg

    async def get_messages(self, entity: SimpleNamespace, *, ids: int) -> FakeMessage | None:
        self.fetch_count += 1
        return self.messages.get(ids)

    async def download_media(self, message: FakeMessage, *, file: str) -> str:
        self.download_attempts += 1
        if self.expire_first_download and self.download_attempts == 1:
            raise FileReferenceExpiredError(request=None)
        Path(file).write_bytes(message._data)
        return file


def test_upload_metadata_exists_and_atomic_download(tmp_path: Path) -> None:
    async def scenario() -> None:
        src = tmp_path / "doc.bin"
        dst = tmp_path / "out.bin"
        src.write_bytes(b"payload-bytes")

        client = FakeTelethonClient()
        gateway = TelethonGateway(client, storage_channel="private_channel")

        info = await gateway.upload(str(src), "doc.bin")
        assert info.chat_id == "-100123456"
        assert info.message_id == "42"
        assert info.document_id == "999"
        assert info.size_bytes == 13

        assert await gateway.exists(info.chat_id, info.message_id) is True
        assert await gateway.exists(info.chat_id, "999") is False

        meta = await gateway.get_metadata(info.chat_id, info.message_id)
        assert meta.size_bytes == 13

        size = await gateway.download(info.chat_id, info.message_id, str(dst))
        assert size == 13
        assert dst.read_bytes() == b"payload-bytes"

        with pytest.raises(RemoteNotFoundError):
            await gateway.get_metadata(info.chat_id, "777")

    asyncio.run(scenario())


def test_download_refreshes_expired_file_reference_once(tmp_path: Path) -> None:
    async def scenario() -> None:
        src = tmp_path / "a.txt"
        dst = tmp_path / "b.txt"
        src.write_bytes(b"retry-ok")

        client = FakeTelethonClient(expire_first_download=True)
        gateway = TelethonGateway(client, storage_channel="private_channel")
        info = await gateway.upload(str(src), "a.txt")

        size = await gateway.download(info.chat_id, info.message_id, str(dst))
        assert size == 8
        assert dst.read_bytes() == b"retry-ok"
        assert client.download_attempts == 2
        assert client.fetch_count >= 2

    asyncio.run(scenario())


def test_rejects_cross_chat_access_symlinks_and_empty_download(tmp_path: Path) -> None:
    async def scenario() -> None:
        src = tmp_path / "real.txt"
        src.write_bytes(b"ok")
        link = tmp_path / "link.txt"
        link.symlink_to(src)
        dst = tmp_path / "existing.txt"
        dst.write_bytes(b"keep-me")

        client = FakeTelethonClient()
        gateway = TelethonGateway(client, storage_channel="private_channel")
        info = await gateway.upload(str(src), "real.txt")

        with pytest.raises(InvalidRequestError):
            await gateway.get_metadata("-1009999999", info.message_id)

        with pytest.raises(InvalidRequestError):
            await gateway.upload(str(link), "link.txt")

        with pytest.raises(InvalidRequestError):
            await gateway.upload("relative.txt", "rel.txt")

        with pytest.raises(InvalidRequestError):
            await gateway.download(info.chat_id, info.message_id, "relative-out.txt")

        dl_link = tmp_path / "dl_link.txt"
        dl_link.symlink_to(dst)
        with pytest.raises(InvalidRequestError):
            await gateway.download(info.chat_id, info.message_id, str(dl_link))
        assert dst.read_bytes() == b"keep-me"

        with pytest.raises(InvalidRequestError):
            await gateway.download(info.chat_id, info.message_id, str(tmp_path))

        async def return_none(message: FakeMessage, *, file: str) -> None:
            return None

        client.download_media = return_none  # type: ignore[method-assign]
        with pytest.raises(RemoteNotFoundError):
            await gateway.download(info.chat_id, info.message_id, str(dst))
        assert dst.read_bytes() == b"keep-me"

    asyncio.run(scenario())


def test_upload_flood_wait_propagates_retry_after_seconds(tmp_path):
    from telethon.errors import FloodWaitError
    from telegram_service.errors import RateLimitedError
    from telegram_service.protocol import make_error_response

    sample = tmp_path / "f.bin"
    sample.write_bytes(b"data")

    class _FloodClient:
        async def get_entity(self, target):
            return type("E", (), {"id": 999})()

        async def send_file(self, *args, **kwargs):
            raise FloodWaitError(request=None, capture=17)

    gw = TelethonGateway(_FloodClient(), "-100999")
    with pytest.raises(RateLimitedError) as exc_info:
        asyncio.run(gw.upload(str(sample), "f.bin"))
    assert exc_info.value.retry_after_seconds == 17
    env = make_error_response("r1", exc_info.value.code, exc_info.value.message, retry_after_seconds=17)
    assert env["error"]["retry_after_seconds"] == 17
