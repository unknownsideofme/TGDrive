# Security Notes

- **Credentials:** `TG_API_ID`, `TG_API_HASH`, and `TG_STORAGE_CHANNEL` are stored in macOS Keychain (`com.telegramdrive.credentials`), never in SQLite or git.
- **Sessions & DBs:** `~/.telegram_drive/` is `0700`; `telegram.session`, `metadata.db`, and the IPC socket are `0600`.
- **IPC hardening:** strict JSON type checks, frame-size limits, `chat_id` scoping to the configured storage channel, symlink rejection on upload/download, generic internal error messages.
- **SQL & paths:** parameterized SQLite queries only; path normalization rejects traversal (`..`), relative paths, and NUL bytes.
- **Cloud privacy:** files in standard private Telegram channels/groups are **not** end-to-end encrypted by Telegram. Avoid uploading sensitive unencrypted data.
- **Distribution:** current macOS `.dmg`/`.app` releases are ad-hoc signed (Developer ID notarization tracked in issue #13).
