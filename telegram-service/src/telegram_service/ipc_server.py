"""Asyncio Unix Domain Socket server exposing StorageGateway via IPC protocol v1."""

from __future__ import annotations

import asyncio
import hmac
import logging
import os
import stat
from typing import Any

from .errors import AuthRequiredError, InvalidRequestError, RateLimitedError, ServiceError

logger = logging.getLogger(__name__)
from .protocol import (
    encode_frame,
    make_error_response,
    make_success_response,
    read_frame,
    validate_request,
)
from .storage_gateway import RemoteFileInfo, StorageGateway


def _require_str(payload: dict[str, Any], key: str) -> str:
    value = payload.get(key)
    if not isinstance(value, str) or not value:
        raise InvalidRequestError(f"Missing or invalid field: {key}")
    return value


def _serialize_file_info(info: RemoteFileInfo) -> dict[str, Any]:
    return {
        "chat_id": info.chat_id,
        "message_id": info.message_id,
        "document_id": info.document_id,
        "size": info.size_bytes,
        "uploaded_at": info.uploaded_at,
    }


class IpcServer:
    def __init__(self, socket_path: str, gateway: StorageGateway, *, auth_token: str | None = None) -> None:
        self._socket_path = socket_path
        self._gateway = gateway
        self._auth_token = auth_token
        self._server: asyncio.AbstractServer | None = None
        self._active_tasks: dict[str, asyncio.Task[dict[str, Any]]] = {}
        self._transfers: dict[str, dict[str, Any]] = {}

    async def start(self) -> None:
        parent = os.path.dirname(self._socket_path)
        if parent:
            os.makedirs(parent, mode=0o700, exist_ok=True)
        if os.path.lexists(self._socket_path):
            if not stat.S_ISSOCK(os.lstat(self._socket_path).st_mode):
                raise InvalidRequestError("Refusing to overwrite non-socket path")
            os.unlink(self._socket_path)

        # Restrict permissions from creation so there is no race window before chmod.
        old_umask = os.umask(0o077)
        try:
            self._server = await asyncio.start_unix_server(
                self._handle_client,
                path=self._socket_path,
            )
            os.chmod(self._socket_path, 0o600)
        finally:
            os.umask(old_umask)

    async def stop(self) -> None:
        if self._server is not None:
            self._server.close()
            await self._server.wait_closed()
            self._server = None
        if os.path.exists(self._socket_path):
            os.unlink(self._socket_path)

    async def serve_forever(self) -> None:
        if self._server is None:
            await self.start()
        assert self._server is not None
        async with self._server:
            await self._server.serve_forever()

    async def _dispatch(self, request_id: str, operation: str, payload: dict[str, Any]) -> dict[str, Any]:
        if operation == "upload":
            info = await self._gateway.upload(
                _require_str(payload, "local_path"),
                _require_str(payload, "filename"),
            )
            return _serialize_file_info(info)

        if operation == "download":
            dest = _require_str(payload, "destination_path")
            size = await self._gateway.download(
                _require_str(payload, "chat_id"),
                _require_str(payload, "message_id"),
                dest,
            )
            return {"destination_path": dest, "size": size}

        if operation == "get_metadata":
            info = await self._gateway.get_metadata(
                _require_str(payload, "chat_id"),
                _require_str(payload, "message_id"),
            )
            return _serialize_file_info(info)

        if operation == "exists":
            found = await self._gateway.exists(
                _require_str(payload, "chat_id"),
                _require_str(payload, "message_id"),
            )
            return {"exists": found}

        if operation == "delete":
            deleted = await self._gateway.delete(
                _require_str(payload, "chat_id"),
                _require_str(payload, "message_id"),
            )
            return {"deleted": deleted}
        if operation == "list_transfers":
            return {"transfers": list(self._transfers.values())}

        if operation == "cancel":
            target_id = _require_str(payload, "target_request_id")
            task = self._active_tasks.get(target_id)
            if task is None or task.done():
                return {"cancelled": False, "target_request_id": target_id}
            task.cancel()
            return {"cancelled": True, "target_request_id": target_id}

        raise InvalidRequestError(f"Unknown operation: {operation}")

    async def _handle_client(
        self,
        reader: asyncio.StreamReader,
        writer: asyncio.StreamWriter,
    ) -> None:
        try:
            while True:
                request_id: str | None = None
                close_after = False
                try:
                    message = await read_frame(reader)
                    if message is None:
                        break
                except ServiceError as exc:
                    response = make_error_response(None, exc.code, exc.message)
                    close_after = True
                else:
                    try:
                        request_id = message.get("request_id") if isinstance(message.get("request_id"), str) else None
                        if self._auth_token is not None:
                            provided = message.get("auth_token")
                            if not isinstance(provided, str) or not hmac.compare_digest(provided, self._auth_token):
                                close_after = True
                                raise AuthRequiredError("Invalid or missing IPC auth token")
                        req_id, operation, payload = validate_request(message)
                        if operation in ("upload", "download"):
                            self._transfers[req_id] = {
                                "request_id": req_id,
                                "operation": operation,
                                "bytes_done": 0,
                                "bytes_total": int(payload.get("size", 0)) if isinstance(payload.get("size"), int) else 0,
                            }
                        task = asyncio.create_task(self._dispatch(req_id, operation, payload))
                        self._active_tasks[req_id] = task
                        try:
                            result = await task
                            response = make_success_response(req_id, result)
                        except asyncio.CancelledError:
                            response = make_error_response(req_id, "CANCELLED", "Operation cancelled")
                        finally:
                            self._active_tasks.pop(req_id, None)
                            self._transfers.pop(req_id, None)
                    except ServiceError as exc:
                        retry_after = exc.retry_after_seconds if isinstance(exc, RateLimitedError) else None
                        response = make_error_response(
                            request_id, exc.code, exc.message, retry_after_seconds=retry_after
                        )
                    except Exception:  # noqa: BLE001 - avoid leaking internal details over IPC
                        logger.exception("Unhandled IPC request error")
                        response = make_error_response(request_id, "INTERNAL_ERROR", "Internal server error")

                writer.write(encode_frame(response))
                await writer.drain()
                if close_after:
                    break
        finally:
            writer.close()
            await writer.wait_closed()


class LoopbackIpcServer(IpcServer):
    """Cross-platform 127.0.0.1 TCP IPC server guarded by a per-launch bearer token."""

    def __init__(self, gateway: StorageGateway, auth_token: str, *, host: str = "127.0.0.1", port: int = 0) -> None:
        if host != "127.0.0.1":
            raise InvalidRequestError("LoopbackIpcServer must bind strictly to 127.0.0.1")
        if not auth_token:
            raise InvalidRequestError("LoopbackIpcServer requires a non-empty auth_token")
        super().__init__("", gateway, auth_token=auth_token)
        self._host = host
        self._requested_port = port
        self.bound_port: int = 0

    async def start(self) -> None:
        self._server = await asyncio.start_server(
            self._handle_client,
            host=self._host,
            port=self._requested_port,
        )
        sock = self._server.sockets[0]
        self.bound_port = int(sock.getsockname()[1])

    async def stop(self) -> None:
        if self._server is not None:
            self._server.close()
            await self._server.wait_closed()
            self._server = None
