# IPC Protocol (v1)

Frames are encoded as a 4-byte big-endian unsigned length prefix followed by UTF-8 JSON (max frame size: `1 MiB`).

## Request Envelope
```json
{"version": 1, "request_id": "req-1", "operation": "upload", "payload": {"local_path": "/abs/path", "filename": "a.txt", "size": 42}}
```

## Operations
- `upload` — uploads local absolute regular file (symlinks rejected) to the configured storage channel.
- `download` — atomically downloads message media to an absolute destination path (refreshes expired `file_reference` once).
- `get_metadata` — returns remote `chat_id`, `message_id`, `document_id`, `size`, `uploaded_at`.
- `exists` — checks whether remote message exists with downloadable media.

## Responses
- Success: `{"version": 1, "request_id": "...", "status": "success", "payload": {...}}`
- Error: `{"version": 1, "request_id": "...", "status": "error", "error": {"code": "...", "message": "..."}}`

Error codes: `NOT_FOUND`, `AUTH_REQUIRED`, `RATE_LIMITED`, `UNSUPPORTED_VERSION`, `INVALID_REQUEST`, `NETWORK_ERROR`, `INTERNAL_ERROR`.

Unix socket permissions are `0600` inside a `0700` state directory.
