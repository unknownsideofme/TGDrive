# Database Schema (SQLite, v5)

All queries use parameterized statements and foreign keys (`PRAGMA foreign_keys = ON`, `journal_mode = WAL`). File permissions are restricted to `0600` on POSIX.

- **v1:** `schema_version`, `inode_sequence` (monotonic, root = `1`), `directories`, `files` (soft deletion via `deleted_at`).
- **v2:** `cache_entries` (`file_id`, `local_path`, `size`, `last_accessed`, `checksum`, `cache_status`).
- **v3:** `operations` (`id`, `operation_type`, `file_id`, `status`, `retry_count`, `error_message`, timestamps).
- **v4:** `permissions` column on `directories` (`0755` default) and `files` (`0644` default).
- **v5:** nullable `symlink_target` column on `files` (`remote_status = 'SYMLINK'`; local-only).

No Telegram API keys, hashes, or session data are stored in SQLite.
