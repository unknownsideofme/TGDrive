# TelegramDrive

A macOS virtual cloud drive that stores file contents in a private Telegram group/channel while keeping the directory hierarchy, inodes, cache, and operation queue in local SQLite (`0600`).

## Architecture

- **`core/`** — domain types, path validation, `ReadOnlyFs`, `VirtualFsService`, `RecoveryService` (zero FUSE/SQLite/Telegram deps)
- **`metadata/`** — RAII SQLite wrapper, schema migrations v1–v4 (`directories`, `files`, `cache_entries`, `operations`), `InodeManager`, repositories
- **`storage/`** — streaming SHA-256 (`CommonCrypto`), `0700`/`0600` `LocalStagingStore`, bounded `UploadManager` (backoff retries), `DownloadManager` (dedup + size/SHA-256 verify + atomic install), LRU `CacheManager` (pinning + un-uploaded protection)
- **`ipc/`** — length-prefixed JSON protocol v1 over Unix domain socket (`0600`)
- **`filesystem/`** — thin macFUSE 3 (`backend=fskit`) adapter with persisted `chmod`/`utimens`, `access`, `xattr` responses
- **`telegram-service/`** — Python 3.11 + Telethon MTProto daemon (restricted to configured storage channel, `FileReferenceExpiredError` refresh, atomic downloads)
- **`macos-app/`** — SwiftPM SwiftUI menu-bar app (Keychain credentials, read-only SQLite status, mount/unmount controls, Launch at Login)

## Quickstart

1. Enable **macFUSE** in **System Settings → General → Login Items & Extensions → File System Extensions**.
2. Build & test everything:
   ```bash
   ./scripts/build.sh
   ```
3. Run the Telegram service (first run prompts for phone/OTP and saves `~/.telegram_drive/telegram.session` as `0600`):
   ```bash
   export TG_API_ID=your_id
   export TG_API_HASH=your_hash
   export TG_STORAGE_CHANNEL=-your_group_or_channel_id
   PYTHONPATH=telegram-service/src telegram-service/.venv/bin/python -m telegram_service
   ```
4. Mount `~/TelegramDrive` (in another terminal):
   ```bash
   ./scripts/mount.sh
   ```
5. Unmount cleanly:
   ```bash
   ./scripts/unmount.sh
   ```

## Security & Privacy Notes

- Never commit `.env`, `*.session`, `*.db`, or `*.sock` (all ignored in `.gitignore`).
- Ordinary Telegram channel/group files are **not** end-to-end encrypted; data stored in Telegram is subject to Telegram's cloud-storage and account policies.
- Unix sockets, staging directories, SQLite DBs, and Telethon session files are created with owner-only permissions (`0700` / `0600`).
- App bundle signing/notarization and `.dmg` distribution require an Apple Developer ID certificate and are intentionally not automated with self-signed certs.

## Tests & Coverage

```bash
./scripts/coverage.sh
./tests/integration/test_ipc_roundtrip.sh build/tgdrive_ipc_smoke
./tests/integration/test_mount.sh build/telegram_drive
./tests/integration/test_metadata_mount.sh build/telegram_drive
./tests/integration/test_writable_mount.sh build/telegram_drive
./tests/integration/test_lazy_download_mount.sh build/telegram_drive
./tests/integration/test_cache_eviction_mount.sh build/telegram_drive
```
