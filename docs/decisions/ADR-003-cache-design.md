# ADR-003: Bounded Local Staging & LRU Cache

## Context
Telegram is remote object storage with API latency and rate limits. Files must stay writable asynchronously and readable lazily without exhausting local disk space.

## Decision
Use `~/.telegram_drive/staging` for both local upload staging and downloaded cache files, tracked in SQLite `cache_entries` with LRU eviction (default `512 MiB`).

## Consequences
- Un-uploaded and actively pinned files are never evicted (local disk usage can temporarily exceed the cache budget during large uploads).
- macOS `._*` AppleDouble sidecars stay local and are excluded from cache budget and Telegram uploads.
- Downloads use atomic temp-file replacement with size and constant-time SHA-256 verification.
