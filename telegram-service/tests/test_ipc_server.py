import pytest
import asyncio
import os
import stat
import tempfile
from pathlib import Path

from telegram_service.errors import RemoteNotFoundError
from telegram_service.ipc_server import IpcServer
from telegram_service.protocol import encode_frame, read_frame
from telegram_service.storage_gateway import RemoteFileInfo


class FakeGateway:
    def __init__(self) -> None:
        self.files: dict[tuple[str, str], bytes] = {}
        self.counter = 0

    async def upload(self, local_path: str, filename: str) -> RemoteFileInfo:
        data = Path(local_path).read_bytes()
        self.counter += 1
        msg_id = str(self.counter)
        self.files[("chat-1", msg_id)] = data
        return RemoteFileInfo(
            chat_id="chat-1",
            message_id=msg_id,
            document_id=f"doc-{msg_id}",
            size_bytes=len(data),
            uploaded_at=1700000000,
        )

    async def download(self, chat_id: str, message_id: str, destination_path: str) -> int:
        key = (chat_id, message_id)
        if key not in self.files:
            raise RemoteNotFoundError(f"missing {message_id}")
        Path(destination_path).write_bytes(self.files[key])
        return len(self.files[key])

    async def get_metadata(self, chat_id: str, message_id: str) -> RemoteFileInfo:
        key = (chat_id, message_id)
        if key not in self.files:
            raise RemoteNotFoundError(f"missing {message_id}")
        return RemoteFileInfo(
            chat_id=chat_id,
            message_id=message_id,
            document_id=f"doc-{message_id}",
            size_bytes=len(self.files[key]),
            uploaded_at=1700000000,
        )

    async def exists(self, chat_id: str, message_id: str) -> bool:
        return (chat_id, message_id) in self.files


async def _send(socket_path: str, request: dict) -> dict:
    reader, writer = await asyncio.open_unix_connection(socket_path)
    writer.write(encode_frame(request))
    await writer.drain()
    response = await read_frame(reader)
    writer.close()
    await writer.wait_closed()
    assert response is not None
    return response


def test_ipc_server_roundtrip_and_restrictive_socket_permissions(tmp_path: Path) -> None:
    async def scenario() -> None:
        sock_dir = tempfile.TemporaryDirectory(prefix="tgd-", dir="/tmp")
        sock = str(Path(sock_dir.name) / "s.sock")
        src = tmp_path / "src.txt"
        dst = tmp_path / "dst.txt"
        src.write_bytes(b"hello telegram")

        server = IpcServer(sock, FakeGateway())
        await server.start()
        try:
            mode = stat.S_IMODE(os.stat(sock).st_mode)
            assert mode == 0o600

            up = await _send(
                sock,
                {
                    "version": 1,
                    "request_id": "u1",
                    "operation": "upload",
                    "payload": {"local_path": str(src), "filename": "src.txt"},
                },
            )
            assert up["status"] == "success"
            assert up["request_id"] == "u1"
            chat_id = up["payload"]["chat_id"]
            msg_id = up["payload"]["message_id"]

            ex = await _send(
                sock,
                {
                    "version": 1,
                    "request_id": "e1",
                    "operation": "exists",
                    "payload": {"chat_id": chat_id, "message_id": msg_id},
                },
            )
            assert ex["status"] == "success"
            assert ex["payload"]["exists"] is True

            meta = await _send(
                sock,
                {
                    "version": 1,
                    "request_id": "m1",
                    "operation": "get_metadata",
                    "payload": {"chat_id": chat_id, "message_id": msg_id},
                },
            )
            assert meta["payload"]["size"] == 14
            assert meta["payload"]["document_id"] == "doc-1"

            dl = await _send(
                sock,
                {
                    "version": 1,
                    "request_id": "d1",
                    "operation": "download",
                    "payload": {
                        "chat_id": chat_id,
                        "message_id": msg_id,
                        "destination_path": str(dst),
                    },
                },
            )
            assert dl["status"] == "success"
            assert dst.read_bytes() == b"hello telegram"

            missing = await _send(
                sock,
                {
                    "version": 1,
                    "request_id": "d2",
                    "operation": "get_metadata",
                    "payload": {"chat_id": chat_id, "message_id": "999"},
                },
            )
            assert missing["status"] == "error"
            assert missing["error"]["code"] == "NOT_FOUND"

            bad_ver = await _send(
                sock,
                {"version": 2, "request_id": "v1", "operation": "exists", "payload": {}},
            )
            assert bad_ver["status"] == "error"
            assert bad_ver["error"]["code"] == "UNSUPPORTED_VERSION"
        finally:
            await server.stop()
            sock_dir.cleanup()

    asyncio.run(scenario())


def test_ipc_server_refuses_to_overwrite_regular_file(tmp_path: Path) -> None:
    import pytest
    from telegram_service.errors import InvalidRequestError

    async def scenario() -> None:
        target = tmp_path / "keep.txt"
        target.write_text("important")
        server = IpcServer(str(target), FakeGateway())
        with pytest.raises(InvalidRequestError):
            await server.start()
        assert target.read_text() == "important"

    asyncio.run(scenario())


def test_ipc_server_closes_stream_on_bad_frame_header() -> None:
    import struct

    async def scenario() -> None:
        sock_dir = tempfile.TemporaryDirectory(prefix="tgd-", dir="/tmp")
        sock = str(Path(sock_dir.name) / "s.sock")
        server = IpcServer(sock, FakeGateway())
        await server.start()
        try:
            reader, writer = await asyncio.open_unix_connection(sock)
            writer.write(struct.pack("!I", 0))
            await writer.drain()
            response = await read_frame(reader)
            assert response is not None
            assert response["status"] == "error"
            assert response["error"]["code"] == "INVALID_REQUEST"
            assert await read_frame(reader) is None
            writer.close()
            await writer.wait_closed()
        finally:
            await server.stop()
            sock_dir.cleanup()

    asyncio.run(scenario())


def test_ipc_server_hides_internal_exception_details() -> None:
    class FailingGateway(FakeGateway):
        async def exists(self, chat_id: str, message_id: str) -> bool:
            raise RuntimeError("secret-token-or-path /Users/private/file.db")

    async def scenario() -> None:
        sock_dir = tempfile.TemporaryDirectory(prefix="tgd-", dir="/tmp")
        sock = str(Path(sock_dir.name) / "s.sock")
        server = IpcServer(sock, FailingGateway())
        await server.start()
        try:
            resp = await _send(
                sock,
                {
                    "version": 1,
                    "request_id": "err-1",
                    "operation": "exists",
                    "payload": {"chat_id": "1", "message_id": "2"},
                },
            )
            assert resp["status"] == "error"
            assert resp["error"]["code"] == "INTERNAL_ERROR"
            assert resp["error"]["message"] == "Internal server error"
            assert "secret-token" not in resp["error"]["message"]
        finally:
            await server.stop()
            sock_dir.cleanup()

    asyncio.run(scenario())


def test_ipc_server_lists_and_cancels_in_flight_upload(tmp_path):
    started = asyncio.Event()
    cancelled = asyncio.Event()

    class SlowGateway(FakeGateway):
        async def upload(self, local_path: str, filename: str) -> RemoteFileInfo:
            started.set()
            try:
                await asyncio.sleep(10)
            except asyncio.CancelledError:
                cancelled.set()
                raise
            raise AssertionError("should have been cancelled")

    sock_path = str(Path("/tmp") / f"tgd-cancel-{os.getpid()}.sock")

    async def _run() -> None:
        server = IpcServer(sock_path, SlowGateway())
        await server.start()
        try:
            r1, w1 = await asyncio.open_unix_connection(sock_path)
            w1.write(encode_frame({
                "version": 1,
                "request_id": "slow-1",
                "operation": "upload",
                "payload": {"local_path": "/tmp/a", "filename": "a", "size": 99},
            }))
            await w1.drain()
            await asyncio.wait_for(started.wait(), timeout=2)

            r2, w2 = await asyncio.open_unix_connection(sock_path)
            w2.write(encode_frame({"version": 1, "request_id": "lt", "operation": "list_transfers", "payload": {}}))
            await w2.drain()
            listed = await read_frame(r2)
            assert listed is not None and listed["status"] == "success"
            assert any(t["request_id"] == "slow-1" and t["bytes_total"] == 99 for t in listed["payload"]["transfers"])

            w2.write(encode_frame({"version": 1, "request_id": "c1", "operation": "cancel", "payload": {"target_request_id": "slow-1"}}))
            await w2.drain()
            c_res = await read_frame(r2)
            assert c_res is not None and c_res["payload"]["cancelled"] is True

            w2.write(encode_frame({"version": 1, "request_id": "c2", "operation": "cancel", "payload": {"target_request_id": "missing"}}))
            await w2.drain()
            c_miss = await read_frame(r2)
            assert c_miss is not None and c_miss["payload"]["cancelled"] is False
            w2.close(); await w2.wait_closed()

            resp1 = await asyncio.wait_for(read_frame(r1), timeout=2)
            assert resp1 is not None and resp1["status"] == "error" and resp1["error"]["code"] == "CANCELLED"
            assert cancelled.is_set()
            w1.close(); await w1.wait_closed()
        finally:
            await server.stop()

    asyncio.run(_run())


def test_loopback_ipc_server_enforces_token_and_loopback_host():
    from telegram_service.errors import InvalidRequestError
    from telegram_service.ipc_server import LoopbackIpcServer

    with pytest.raises(InvalidRequestError):
        LoopbackIpcServer(FakeGateway(), "tok", host="0.0.0.0")
    with pytest.raises(InvalidRequestError):
        LoopbackIpcServer(FakeGateway(), "")

    async def _run() -> None:
        server = LoopbackIpcServer(FakeGateway(), "secret-token")
        await server.start()
        try:
            assert server.bound_port > 0
            # Missing token -> AUTH_REQUIRED
            r, w = await asyncio.open_connection("127.0.0.1", server.bound_port)
            w.write(encode_frame({"version": 1, "request_id": "r1", "operation": "exists", "payload": {"chat_id": "1", "message_id": "2"}}))
            await w.drain()
            bad = await read_frame(r)
            w.close(); await w.wait_closed()
            assert bad is not None and bad["error"]["code"] == "AUTH_REQUIRED"

            # Valid token -> success
            r, w = await asyncio.open_connection("127.0.0.1", server.bound_port)
            w.write(encode_frame({"version": 1, "request_id": "r2", "auth_token": "secret-token", "operation": "exists", "payload": {"chat_id": "1", "message_id": "2"}}))
            await w.drain()
            ok = await read_frame(r)
            w.close(); await w.wait_closed()
            assert ok is not None and ok["status"] == "success"
        finally:
            await server.stop()

    asyncio.run(_run())
