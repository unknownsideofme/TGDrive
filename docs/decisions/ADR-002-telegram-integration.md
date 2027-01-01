# ADR-002: Separate Python/Telethon Process over Unix Domain Socket

## Context
Telegram's MTProto client ecosystem is mature in Python (`Telethon`). Embedding Python into the C++ FUSE daemon couples network stalls and crashes to filesystem callbacks.

## Decision
Run Telethon as a separate child process (`tgdrive-service`) communicating over a length-prefixed JSON v1 protocol on a user-only (`0600`) Unix Domain Socket (with a token-authenticated loopback TCP option planned for Windows).

## Consequences
- Filesystem reads/writes stay isolated from Telethon crashes and restarts.
- Python dependencies freeze cleanly into a single PyInstaller helper inside `TGDrive.app/Contents/Helpers/`.
