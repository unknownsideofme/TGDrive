"""Length-prefixed JSON framing and validation for IPC protocol v1."""

from __future__ import annotations

import asyncio
import json
import struct
from typing import Any

from .errors import InvalidRequestError, UnsupportedVersionError

PROTOCOL_VERSION = 1
HEADER_STRUCT = struct.Struct("!I")
MAX_FRAME_BYTES = 1024 * 1024


def encode_frame(payload: dict[str, Any]) -> bytes:
    body = json.dumps(payload, separators=(",", ":")).encode("utf-8")
    if len(body) > MAX_FRAME_BYTES:
        raise InvalidRequestError(f"Frame exceeds limit ({len(body)} > {MAX_FRAME_BYTES})")
    return HEADER_STRUCT.pack(len(body)) + body


async def read_frame(reader: asyncio.StreamReader) -> dict[str, Any] | None:
    try:
        header = await reader.readexactly(HEADER_STRUCT.size)
    except asyncio.IncompleteReadError as exc:
        if not exc.partial:
            return None
        raise InvalidRequestError("Truncated IPC frame header") from exc

    (length,) = HEADER_STRUCT.unpack(header)
    if length == 0 or length > MAX_FRAME_BYTES:
        raise InvalidRequestError(f"Invalid IPC frame length: {length}")

    try:
        raw = await reader.readexactly(length)
    except asyncio.IncompleteReadError as exc:
        raise InvalidRequestError("Truncated IPC frame payload") from exc

    try:
        message = json.loads(raw.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise InvalidRequestError("Malformed JSON in IPC frame") from exc

    if not isinstance(message, dict):
        raise InvalidRequestError("IPC frame root must be a JSON object")
    return message


def validate_request(message: dict[str, Any]) -> tuple[str, str, dict[str, Any]]:
    version = message.get("version")
    if isinstance(version, bool) or version != PROTOCOL_VERSION:
        raise UnsupportedVersionError(f"Unsupported protocol version: {version!r}")

    request_id = message.get("request_id")
    operation = message.get("operation")
    payload = message.get("payload")

    if not isinstance(request_id, str) or not request_id:
        raise InvalidRequestError("request_id must be a non-empty string")
    if not isinstance(operation, str) or not operation:
        raise InvalidRequestError("operation must be a non-empty string")
    if not isinstance(payload, dict):
        raise InvalidRequestError("payload must be a JSON object")

    return request_id, operation, payload


def make_success_response(request_id: str, payload: dict[str, Any]) -> dict[str, Any]:
    return {
        "version": PROTOCOL_VERSION,
        "request_id": request_id,
        "status": "success",
        "payload": payload,
    }


def make_error_response(
    request_id: str | None,
    code: str,
    message: str,
    *,
    retry_after_seconds: int | None = None,
) -> dict[str, Any]:
    error: dict[str, Any] = {"code": code, "message": message}
    if retry_after_seconds is not None and retry_after_seconds >= 0:
        error["retry_after_seconds"] = retry_after_seconds
    return {
        "version": PROTOCOL_VERSION,
        "request_id": request_id or "",
        "status": "error",
        "error": error,
    }
