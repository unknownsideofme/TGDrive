# Architecture

TGDrive uses a layered Clean Architecture separating virtual filesystem logic from macFUSE, SQLite, and Telegram MTProto:

- **`core/`** — pure C++20 domain models (`NodeAttributes`, `FileRecord`, `DirectoryRecord`), interfaces (`IReadOnlyFilesystem`, `IMutableMetadataFilesystem`, `IWritableFileContent`, `IStorageBackend`, `ICacheManager`), `VirtualFsService`, and `RecoveryService`. Zero FUSE, SQLite, or Telegram dependencies.
- **`filesystem/`** — thin `FuseAdapter` mapping POSIX/macFUSE 3 callbacks (`backend=fskit,local`) to `core/` interfaces.
- **`metadata/`** — SQLite repository implementations (`schema.cpp` v5, `database.cpp`, `inode_manager.cpp`, file/directory/cache/operation repos).
- **`storage/`** — `LocalStagingStore` (atomic writes + SHA-256), `UploadManager`, `DownloadManager` (per-file deduplication), and `CacheManager` (LRU eviction, pins).
- **`ipc/`** — length-prefixed JSON v1 transport (`UnixSocketClient` on macOS/Linux; `LoopbackTcpClient` added for cross-platform/Windows) and `IpcStorageBackend`.
- **`telegram-service/`** — isolated Python + Telethon process talking MTProto to the configured private channel/group.
- **`macos-app/`** — thin SwiftUI app (`TGDrive.app`) exposing Mount, Unmount, Status, and first-time setup wizard.
