import asyncio
import struct

import pytest

from telegram_service.errors import InvalidRequestError, UnsupportedVersionError
from telegram_service.protocol import (
    HEADER_STRUCT,
    MAX_FRAME_BYTES,
    PROTOCOL_VERSION,
    encode_frame,
    read_frame,
    validate_request,
)


def _read_chunks(chunks: list[bytes]) -> dict | None:
    async def run() -> dict | None:
        reader = asyncio.StreamReader()
        for chunk in chunks:
            reader.feed_data(chunk)
        reader.feed_eof()
        return await read_frame(reader)

    return asyncio.run(run())


def test_encode_and_read_frame_handles_partial_chunks() -> None:
    frame = encode_frame({"version": PROTOCOL_VERSION, "request_id": "r1"})
    result = _read_chunks([frame[:2], frame[2:5], frame[5:]])
    assert result == {"version": PROTOCOL_VERSION, "request_id": "r1"}


def test_read_frame_returns_none_on_clean_eof() -> None:
    assert _read_chunks([]) is None


def test_read_frame_rejects_oversized_and_zero_lengths() -> None:
    with pytest.raises(InvalidRequestError):
        _read_chunks([HEADER_STRUCT.pack(0)])
    with pytest.raises(InvalidRequestError):
        _read_chunks([HEADER_STRUCT.pack(MAX_FRAME_BYTES + 1)])


def test_read_frame_rejects_malformed_json_and_truncated_body() -> None:
    bad_json = b"{not-json"
    with pytest.raises(InvalidRequestError):
        _read_chunks([HEADER_STRUCT.pack(len(bad_json)) + bad_json])
    with pytest.raises(InvalidRequestError):
        _read_chunks([struct.pack("!I", 10) + b"abc"])


def test_validate_request_checks_version_and_required_fields() -> None:
    req_id, op, payload = validate_request(
        {"version": 1, "request_id": "abc", "operation": "exists", "payload": {"chat_id": "1", "message_id": "2"}}
    )
    assert (req_id, op) == ("abc", "exists")
    assert payload == {"chat_id": "1", "message_id": "2"}

    with pytest.raises(UnsupportedVersionError):
        validate_request({"version": 99, "request_id": "a", "operation": "exists", "payload": {}})

    with pytest.raises(UnsupportedVersionError):
        validate_request({"version": True, "request_id": "a", "operation": "exists", "payload": {}})

    with pytest.raises(InvalidRequestError):
        validate_request({"version": 1, "request_id": "", "operation": "exists", "payload": {}})
