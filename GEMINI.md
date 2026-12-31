# TelegramDrive — Project Specification & Engineering Guidelines

> **Project:** TelegramDrive  
> **Type:** Telegram-backed virtual cloud filesystem for macOS  
> **Primary Platform:** macOS 26 (Tahoe), Apple Silicon  
> **Primary Language:** C++17/20  
> **Telegram Integration:** Python + Telethon (MTProto)  
> **Filesystem Integration:** macFUSE / FSKit-compatible architecture  
> **Metadata Storage:** SQLite  
> **Status:** Initial development

---

# 1. Project Overview

## 1.1 Vision

TelegramDrive is a personal cloud storage application that uses Telegram as its remote storage backend while presenting a conventional filesystem interface directly inside macOS Finder.

The primary objective is to create an application that behaves similarly to Google Drive, Dropbox or OneDrive from the user's perspective, but stores actual file contents in a private Telegram channel or Telegram Saved Messages.

Users should be able to interact with TelegramDrive just like any other mounted drive.

The user should not need to understand Telegram APIs, Telegram messages, file identifiers or the underlying storage implementation.

From the user's perspective, TelegramDrive should simply be another drive available in Finder.

## 1.2 Core Concept

Telegram does not provide a conventional hierarchical filesystem.

It provides:
- Chats and channels.
- Messages.
- Media attachments.
- File identifiers.
- Message identifiers.
- File download and upload operations.

TelegramDrive will introduce a virtual filesystem abstraction over these primitives.

Every file uploaded to Telegram will have a corresponding metadata record in the local database.

The database will maintain the logical filesystem hierarchy, while Telegram stores the actual file contents.

Example:

```text
Finder
│
├── Macintosh HD
│
├── Google Drive
│
└── TelegramDrive
    │
    ├── Documents
    │   ├── Resume.pdf
    │   └── Notes.pdf
    │
    ├── Projects
    │   ├── TelegramDrive
    │   │   ├── main.cpp
    │   │   └── CMakeLists.txt
    │   │
    │   └── CacheEngine
    │
    ├── Images
    │   ├── Screenshot.png
    │   └── Wallpaper.jpg
    │
    └── Videos
        └── demo.mp4
```

The directory hierarchy above is virtual and maintained by TelegramDrive.

The corresponding files are stored as Telegram media messages in the configured private storage channel.

---

# 2. Product Goals

The project must ultimately deliver a complete cloud-drive experience.

The following are the intended capabilities of the final product, not merely the initial prototype.

## 2.1 Native Finder Integration

TelegramDrive must:
- Appear under Finder → Locations.
- Have a recognizable volume name and application icon.
- Support browsing directories.
- Support file previews where macOS supports them.
- Support opening files using their default applications.
- Support drag-and-drop uploads.
- Support copying and moving files.
- Support renaming files and directories.
- Support creating and deleting directories.
- Support file metadata such as size, type and modification date.
- Support standard Finder interactions.
- Support mounting and unmounting.
- Support automatic mounting when the user logs in.
- Support graceful unmounting and application shutdown.

The user should not need to open a separate web interface to perform normal file operations.

## 2.2 Remote Storage

Telegram must act as the primary remote file-storage backend.

Requirements:
- Upload files to a user-owned private Telegram channel.
- Optionally support Saved Messages and private groups.
- Download files when requested.
- Retrieve file metadata from Telegram.
- Maintain the association between virtual files and Telegram messages.
- Support large files within Telegram's current account and API limits.
- Handle interrupted uploads.
- Retry failed operations.
- Detect missing or deleted Telegram messages.
- Support storage-channel configuration.
- Support multiple storage destinations in the future.

The application must not assume Telegram messages represent folders.

The filesystem hierarchy must remain independent of the Telegram message structure.

## 2.3 File Management

Users must be able to:

- Create files.
- Create directories.
- Rename files.
- Rename directories.
- Move files between directories.
- Move directories.
- Delete files.
- Delete directories.
- Copy files.
- Copy directories.
- View file information.
- Search for files.
- Organize files into nested directory structures.

File operations must maintain filesystem consistency.

## 2.4 Intelligent Caching

Implement a local caching layer to avoid downloading files repeatedly.

Requirements:
- On-demand downloading.
- Configurable cache directory.
- Configurable maximum cache size.
- LRU-based eviction.
- Cache hit and miss tracking.
- Cache invalidation.
- File integrity verification.
- Temporary upload storage.
- Concurrent download management.
- Background prefetching where appropriate.
- Recovery of interrupted downloads.
- Cache cleanup after successful uploads.

Remote storage must not be treated as locally available storage.

A file should be downloaded only when required, unless explicitly prefetched.

## 2.5 Background Synchronization

The application should support:
- Background upload queues.
- Background download queues.
- Automatic retries.
- Network reconnection.
- Operation status tracking.
- Upload progress.
- Download progress.
- Cancellation where safe.
- Recovery after application crashes.
- Recovery after system restarts.
- Queue persistence.

Filesystem operations must remain responsive even when Telegram is slow or unavailable.

## 2.6 Application Experience

Eventually provide a native macOS menu-bar application with:

- Mount/unmount controls.
- Telegram authentication status.
- Current storage destination.
- Upload queue.
- Download queue.
- Storage usage information.
- Cache usage information.
- Recent operations.
- Error notifications.
- Application settings.
- Automatic startup configuration.
- Connection status.

A separate graphical file manager is not required because Finder is the primary interface.

---

# 3. Technology Stack

The following is the proposed initial technology stack.

| Component | Technology |
|---|---|
| Filesystem engine | C++ |
| Filesystem integration | macFUSE / FSKit |
| Build system | CMake |
| Telegram integration | Python |
| Telegram client | Telethon / MTProto |
| IPC | Unix Domain Sockets |
| Metadata database | SQLite |
| Database access | SQLite C API or suitable C++ wrapper |
| Cache | Local filesystem |
| Hashing | SHA-256 |
| Logging | Structured logging |
| Testing | GoogleTest + Python pytest |
| Native application | Swift / SwiftUI |
| Packaging | macOS application bundle |

Use modern C++ wherever possible.

Prefer C++20 if the selected macFUSE interface and dependencies support it. Otherwise, use C++17.

Do not introduce dependencies without evaluating their maintenance status, compatibility and licensing.

## 3.1 Technology Boundaries

C++ owns:
- Filesystem operations.
- Virtual inode management.
- Filesystem metadata access.
- Cache coordination.
- Operation scheduling.
- Filesystem consistency.
- IPC client.
- Core business logic.

Python owns:
- Telegram authentication.
- Telegram API communication.
- Uploading files.
- Downloading files.
- Telegram message retrieval.
- Telegram-specific error handling.
- Telegram connection management.

SQLite owns:
- Persistent filesystem metadata.
- Directory hierarchy.
- File-to-message mappings.
- Operation state.
- Cache metadata.
- Synchronization metadata.

macOS integration owns:
- Mount lifecycle.
- Native Finder visibility.
- Menu-bar interface.
- Notifications.
- Application startup.

Do not allow these responsibilities to become mixed.

---

# 4. High-Level Architecture

The application should follow Clean Architecture principles with clearly separated layers.

```text
                         macOS
                           |
                           |
                    +--------------+
                    | Finder       |
                    +--------------+
                           |
                           |
                    +--------------+
                    | Filesystem   |
                    | Adapter      |
                    +--------------+
                           |
                           |
              +--------------------------+
              |     Core Application     |
              |                          |
              |  Filesystem Service      |
              |  File Management         |
              |  Directory Management    |
              |  Storage Orchestration   |
              |  Cache Manager           |
              |  Operation Scheduler     |
              +--------------------------+
                    |             |
                    |             |
             +-----------+  +-----------+
             | Metadata  |  | Storage   |
             | Repository|  | Interface |
             +-----------+  +-----------+
                    |             |
                    |             |
               +--------+   +-------------+
               | SQLite |   | Telegram    |
               |        |   | IPC Client  |
               +--------+   +-------------+
                                  |
                                  |
                          Unix Domain Socket
                                  |
                                  |
                           +-------------+
                           | Python      |
                           | Telegram    |
                           | Service     |
                           +-------------+
                                  |
                                  |
                              Telethon
                                  |
                                  |
                           Telegram API
                                  |
                                  |
                         Private Channel
```

The architecture must support replacing Telegram with another storage provider in the future without rewriting the filesystem engine.

---

# 5. Architectural Principles

## 5.1 SOLID Principles

All major modules and classes must follow SOLID principles.

### Single Responsibility Principle

Every class must have one clearly defined responsibility.

Examples:

- `InodeManager` manages inode identity and lookup.
- `MetadataRepository` handles metadata persistence.
- `CacheManager` handles cache operations.
- `UploadManager` coordinates uploads.
- `TelegramClient` handles Telegram communication.
- `FilesystemOperations` translates filesystem callbacks into application operations.

Avoid classes that simultaneously handle filesystem operations, database queries and Telegram communication.

### Open/Closed Principle

Components should be open for extension but closed for modification.

For example, the storage backend should be replaceable through an abstraction.

```cpp
class IStorageBackend {
public:
    virtual ~IStorageBackend() = default;

    virtual UploadResult upload(
        const UploadRequest& request
    ) = 0;

    virtual DownloadResult download(
        const DownloadRequest& request
    ) = 0;

    virtual FileMetadata getMetadata(
        const RemoteFileId& id
    ) = 0;

    virtual bool exists(
        const RemoteFileId& id
    ) = 0;
};
```

Telegram must implement this interface through an appropriate adapter.

Future implementations could include:
- Google Drive.
- Amazon S3.
- Local storage.
- Another cloud provider.

Do not hardcode Telegram-specific assumptions into generic filesystem components.

### Liskov Substitution Principle

Any implementation of an interface must respect the behavior and contracts expected by its consumers.

For example, replacing a Telegram storage adapter with another backend must not unexpectedly change the semantics of filesystem reads or metadata operations.

### Interface Segregation Principle

Avoid large interfaces containing unrelated operations.

Prefer separate interfaces:

- `IFileReader`
- `IFileWriter`
- `IFileRepository`
- `IDirectoryRepository`
- `ICacheManager`
- `IStorageBackend`
- `IUploadScheduler`
- `IDownloadScheduler`

Only introduce interfaces where they provide meaningful decoupling or testability.

### Dependency Inversion Principle

High-level application logic must depend on abstractions, not concrete Telegram or SQLite implementations.

For example:

```text
FilesystemService
       |
       v
IStorageBackend
       |
       v
TelegramStorageAdapter
```

The filesystem service must not directly invoke Telethon or access Telegram APIs.

## 5.2 Additional Design Principles

Follow:

- DRY: Avoid unnecessary duplication.
- KISS: Prefer understandable implementations over unnecessary abstractions.
- YAGNI: Do not build speculative features without a current requirement.
- Composition over inheritance.
- Explicit ownership and resource management.
- RAII for C++ resource management.
- Immutable identifiers where practical.
- Fail-fast validation.
- Defensive error handling at system boundaries.
- Idempotent background operations.
- Transactional metadata updates.
- Separation of business logic and infrastructure.
- Explicit dependency injection.
- Minimal coupling between modules.

Do not overengineer the MVP, but preserve architectural boundaries from the beginning.

---

# 6. Core Components

## 6.1 Filesystem Adapter

The filesystem adapter is the boundary between macOS filesystem operations and the application core.

It must implement the required filesystem callbacks.

Expected operations:

```text
getattr
readdir
open
read
write
create
mkdir
rename
unlink
rmdir
truncate
flush
fsync
release
statfs
```

Additional callbacks should be implemented where required for Finder compatibility.

Responsibilities:
- Validate filesystem requests.
- Convert filesystem paths into internal file identities.
- Invoke appropriate application services.
- Return valid filesystem error codes.
- Avoid containing storage-specific business logic.

The adapter should remain thin.

## 6.2 Filesystem Service

The filesystem service is responsible for coordinating virtual filesystem operations.

It should:
- Resolve file paths.
- Resolve directory paths.
- Coordinate metadata operations.
- Coordinate file reads and writes.
- Coordinate cache access.
- Schedule remote operations.
- Maintain consistency between components.

It must not directly communicate with Telegram.

## 6.3 Inode Manager

Implement an inode management component.

Requirements:
- Stable inode identifiers.
- Unique inode allocation.
- Path-to-inode resolution.
- Inode-to-path resolution.
- File and directory distinction.
- Metadata lookup.
- Safe inode lifecycle management.

Inode IDs must not be casually regenerated on every directory listing.

The implementation must support stable references during normal filesystem operation.

## 6.4 Metadata Repository

Implement a repository abstraction for metadata persistence.

Use SQLite initially.

Responsibilities:
- File metadata.
- Directory metadata.
- Parent-child relationships.
- Remote storage references.
- File versions.
- Cache information.
- Pending operation states.

Database access must be isolated from business logic.

All database queries must use parameterized statements.

Use transactions for operations involving multiple metadata changes.

## 6.5 Storage Manager

The storage manager coordinates remote file storage.

Responsibilities:
- Upload requests.
- Download requests.
- Remote metadata.
- Remote file references.
- Upload scheduling.
- Download scheduling.
- Retry handling.
- Remote file verification.

It must interact with storage through an interface.

Telegram-specific behavior must remain inside the Telegram adapter and Python service.

## 6.6 Cache Manager

The cache manager handles local storage.

Required features:
- Cache lookup.
- Cache insertion.
- Cache eviction.
- LRU tracking.
- Cache size management.
- Integrity verification.
- Temporary file management.
- Cache cleanup.
- Concurrent access protection.

Cache files should be stored outside the mounted volume.

Never use the mounted filesystem itself as the cache directory.

Use atomic file replacement when finalizing downloaded cache files.

---

# 7. Telegram Integration Architecture

## 7.1 Telegram Backend

Use Telegram MTProto through Telethon.

The Telegram integration must run as a separate process.

Reasons:
- Python Telegram libraries should not be embedded into the C++ filesystem process.
- Network operations must not block filesystem callbacks.
- A crashed Telegram service should not automatically crash the filesystem.
- The service can be restarted independently.
- Telegram-specific implementation can evolve independently.

## 7.2 Storage Destination

Initial supported destination:

A private Telegram channel owned by the user.

Future destination options:
- Saved Messages.
- Private groups.
- Multiple private channels.

Each uploaded file should correspond to a Telegram message containing the file.

Maintain these fields:

```text
telegram_chat_id
telegram_message_id
telegram_document_id
telegram_file_reference
remote_file_size
upload_timestamp
```

Do not assume Telegram file references remain valid forever.

When a stored file reference becomes invalid, retrieve the message again and refresh the necessary remote reference.

## 7.3 IPC Communication

C++ and Python must communicate through a local Unix Domain Socket.

The communication protocol should be versioned.

Use structured JSON messages initially.

Example request:

```json
{
  "version": 1,
  "request_id": "unique-request-id",
  "operation": "upload",
  "payload": {
    "local_path": "/cache/temp/file.pdf",
    "filename": "file.pdf",
    "size": 102400
  }
}
```

Example response:

```json
{
  "version": 1,
  "request_id": "unique-request-id",
  "status": "success",
  "payload": {
    "chat_id": 123456789,
    "message_id": 98765
  }
}
```

The protocol must support:
- Request identification.
- Response correlation.
- Error responses.
- Progress events.
- Cancellation.
- Timeouts.
- Connection recovery.
- Protocol version compatibility.

Use a framed message protocol rather than assuming one socket read always returns one complete JSON document.

The Unix socket must have restrictive permissions and be accessible only to the current user.

---

# 8. Database Design

SQLite is the initial source of truth for the virtual filesystem.

The database should be designed to support future synchronization and recovery.

Suggested schema:

## 8.1 Files Table

```sql
CREATE TABLE files (
    id TEXT PRIMARY KEY,
    inode INTEGER UNIQUE NOT NULL,
    parent_id TEXT NOT NULL,
    name TEXT NOT NULL,
    size INTEGER DEFAULT 0,
    mime_type TEXT,
    sha256 TEXT,
    telegram_chat_id TEXT,
    telegram_message_id TEXT,
    remote_status TEXT NOT NULL,
    created_at INTEGER NOT NULL,
    modified_at INTEGER NOT NULL,
    deleted_at INTEGER
);
```

## 8.2 Directories Table

```sql
CREATE TABLE directories (
    id TEXT PRIMARY KEY,
    inode INTEGER UNIQUE NOT NULL,
    parent_id TEXT,
    name TEXT NOT NULL,
    created_at INTEGER NOT NULL,
    modified_at INTEGER NOT NULL,
    deleted_at INTEGER
);
```

## 8.3 Operations Table

```sql
CREATE TABLE operations (
    id TEXT PRIMARY KEY,
    operation_type TEXT NOT NULL,
    file_id TEXT,
    status TEXT NOT NULL,
    retry_count INTEGER DEFAULT 0,
    error_message TEXT,
    created_at INTEGER NOT NULL,
    updated_at INTEGER NOT NULL
);
```

## 8.4 Cache Table

```sql
CREATE TABLE cache_entries (
    file_id TEXT PRIMARY KEY,
    local_path TEXT NOT NULL,
    size INTEGER NOT NULL,
    last_accessed INTEGER NOT NULL,
    checksum TEXT,
    cache_status TEXT NOT NULL
);
```

These are initial schema definitions, not a restriction against later migrations.

Implement database schema versioning from the beginning.

Use foreign keys where appropriate.

Avoid storing sensitive Telegram credentials in SQLite.

## 8.5 Filesystem Consistency

The database must preserve the logical hierarchy.

Examples:
- Moving a file updates its parent directory.
- Renaming a file does not change its remote Telegram message.
- Renaming a directory must not require uploading its contents again.
- Deleting a virtual file must not necessarily delete the Telegram message.
- Deleting a directory must handle its children safely.

Initially, use soft deletion or a trash mechanism to avoid accidental remote data loss.

---

# 9. File Upload Architecture

Uploading must be asynchronous.

The filesystem write operation must not directly wait for Telegram.

Expected workflow:

```text
Finder
  |
  v
Filesystem Write
  |
  v
Temporary Local File
  |
  v
Flush / Release
  |
  v
Upload Queue
  |
  v
Python Telegram Service
  |
  v
Telegram Channel
  |
  v
Upload Confirmation
  |
  v
Metadata Transaction
  |
  v
Upload Complete
```

Requirements:

1. Create a temporary file.
2. Accept writes into the temporary file.
3. Handle partial and out-of-order writes.
4. Flush file data appropriately.
5. Calculate file checksum.
6. Enqueue upload.
7. Upload asynchronously.
8. Track progress.
9. Retry transient failures.
10. Commit remote references only after successful upload.
11. Finalize metadata.
12. Clean temporary data when safe.

The implementation must distinguish between:
- File data written locally.
- File data queued for upload.
- File data successfully uploaded.
- File data confirmed in metadata.

Do not mark an upload as complete merely because the local file was closed.

## 9.1 Concurrent Writes

Support multiple files being uploaded simultaneously.

Use bounded concurrency.

Do not create an unlimited number of upload tasks.

Protect temporary file state and metadata against concurrent modifications.

---

# 10. File Download Architecture

Downloads should be lazy.

Expected workflow:

```text
Finder requests file
        |
        v
Check local cache
        |
   +----+----+
   |         |
  Hit       Miss
   |         |
   |         v
   |    Download Queue
   |         |
   |         v
   |    Telegram Service
   |         |
   |         v
   |    Temporary File
   |         |
   |         v
   |    Integrity Check
   |         |
   |         v
   |    Atomic Cache Insert
   |         |
   +----+----+
        |
        v
 Return file data
```

Requirements:
- Support partial reads.
- Support offset-based reads.
- Support concurrent reads.
- Avoid downloading the same file multiple times simultaneously.
- Verify downloaded file size.
- Verify SHA-256 when available.
- Handle interrupted downloads.
- Resume downloads where supported by the underlying implementation.
- Clean incomplete temporary files.

---

# 11. Cache Architecture

Implement a bounded local cache.

The cache should support:

- LRU eviction.
- Cache size configuration.
- Minimum free disk space protection.
- File locking where required.
- Atomic writes.
- Concurrent readers.
- Download deduplication.
- Cache integrity validation.
- Background cleanup.

Do not evict a file that is currently being read or written.

A cache entry should have explicit lifecycle states.

Example:

```text
NOT_CACHED
    |
    v
DOWNLOADING
    |
    v
CACHED
    |
    v
EVICTION_PENDING
    |
    v
NOT_CACHED
```

The cache manager must never treat an incomplete download as a valid cache entry.

---

# 12. Error Handling and Recovery

The application must handle:

- Internet disconnection.
- Telegram API unavailability.
- Expired Telegram sessions.
- Authentication failures.
- Rate limits.
- Invalid remote file references.
- Missing Telegram messages.
- Upload failures.
- Download failures.
- Disk-full conditions.
- SQLite errors.
- IPC disconnections.
- Process crashes.
- macOS sleep and wake.
- Filesystem unmounting during active operations.

Use typed errors internally.

Do not silently ignore failures.

Transient errors should use bounded exponential backoff with jitter.

Permanent errors should be reported rather than retried indefinitely.

Pending operations must survive application restarts.

A successful Telegram upload followed by a local database failure must be recoverable without blindly uploading duplicate files.

Use idempotency keys and reconciliation strategies wherever possible.

---

# 13. Concurrency and Thread Safety

Filesystem operations can arrive concurrently.

Design accordingly.

Requirements:
- Thread-safe inode access.
- Thread-safe cache operations.
- Safe database access.
- Concurrent file reads.
- Controlled concurrent uploads.
- Controlled concurrent downloads.
- Operation queue synchronization.
- Cancellation safety.
- Shutdown coordination.

Avoid using one global mutex for the entire filesystem.

Use narrowly scoped locks.

Avoid holding locks during network operations.

Do not block filesystem callbacks on slow Telegram operations.

Prefer asynchronous task scheduling and well-defined state transitions.

---

# 14. Security

Security must be treated as a first-class engineering concern.

Requirements:
- Store Telegram API credentials securely.
- Store authentication sessions with restrictive permissions.
- Never commit API credentials or session files.
- Never expose Telegram session information to the frontend.
- Restrict Unix socket permissions.
- Validate all IPC requests.
- Prevent path traversal.
- Sanitize filenames.
- Use parameterized SQL statements.
- Avoid logging sensitive authentication data.
- Protect temporary files.
- Verify file integrity.
- Handle untrusted remote metadata safely.

Use macOS Keychain for sensitive credentials in the eventual native application.

The application should run without administrator privileges wherever the filesystem implementation permits.

Do not assume Telegram storage provides end-to-end encryption for ordinary channel files.

The user should be informed that files stored in Telegram channels are subject to Telegram's cloud-storage and account policies.

---

# 15. macOS Integration

## 15.1 Filesystem Backend

The filesystem implementation must be isolated behind an abstraction.

Potential backends:
- macFUSE.
- FSKit.

Do not scatter macFUSE-specific types across the application core.

This allows the filesystem backend to change without rewriting the storage engine.

Evaluate macOS 26 compatibility, supported callbacks, Finder behavior and distribution requirements before selecting the final production backend.

## 15.2 Mount Management

Implement a mount manager responsible for:
- Mounting the filesystem.
- Checking mount status.
- Preventing duplicate mounts.
- Unmounting.
- Handling unexpected termination.
- Restarting the filesystem service.
- Cleaning up stale mount state.

## 15.3 Native Application

Eventually build a SwiftUI menu-bar application.

The native application should communicate with the C++ core through a documented local interface.

Do not put filesystem business logic inside SwiftUI.

---

# 16. Project Structure

Use a modular structure.

```text
telegram-drive/
│
├── CMakeLists.txt
├── README.md
├── GEMINI.md
├── LICENSE
├── .gitignore
│
├── docs/
│   ├── architecture.md
│   ├── database-schema.md
│   ├── ipc-protocol.md
│   ├── filesystem-design.md
│   ├── telegram-integration.md
│   ├── security.md
│   └── decisions/
│       ├── ADR-001-filesystem-backend.md
│       ├── ADR-002-telegram-integration.md
│       └── ADR-003-cache-design.md
│
├── core/
│   ├── include/
│   │   └── telegram_drive/
│   │       ├── domain/
│   │       ├── application/
│   │       ├── interfaces/
│   │       └── infrastructure/
│   │
│   └── src/
│       ├── domain/
│       ├── application/
│       └── infrastructure/
│
├── filesystem/
│   ├── include/
│   └── src/
│       ├── filesystem_adapter.cpp
│       ├── inode_manager.cpp
│       └── mount_manager.cpp
│
├── storage/
│   ├── include/
│   └── src/
│       ├── storage_manager.cpp
│       ├── cache_manager.cpp
│       ├── upload_manager.cpp
│       └── download_manager.cpp
│
├── metadata/
│   ├── include/
│   └── src/
│       ├── database.cpp
│       ├── file_repository.cpp
│       ├── directory_repository.cpp
│       └── migrations/
│
├── ipc/
│   ├── include/
│   └── src/
│
├── telegram-service/
│   ├── pyproject.toml
│   ├── src/
│   │   └── telegram_service/
│   │       ├── client.py
│   │       ├── authentication.py
│   │       ├── uploader.py
│   │       ├── downloader.py
│   │       ├── message_repository.py
│   │       ├── ipc_server.py
│   │       └── error_handler.py
│   │
│   └── tests/
│
├── macos-app/
│   ├── Sources/
│   └── Resources/
│
├── tests/
│   ├── unit/
│   ├── integration/
│   ├── filesystem/
│   ├── storage/
│   └── performance/
│
├── scripts/
│   ├── install.sh
│   ├── mount.sh
│   ├── unmount.sh
│   └── development.sh
│
└── build/
```

This is a target logical structure. It does not mean every directory must be created immediately.

Create modules when they become necessary.

---

# 17. Testing Strategy

Testing is mandatory.

## 17.1 Unit Testing

Test:
- Inode allocation.
- Path resolution.
- File metadata.
- Directory hierarchy.
- Cache insertion.
- Cache eviction.
- Cache lookup.
- Database transactions.
- File state transitions.
- Error conversion.

Use GoogleTest for C++.

Use pytest for Python.

## 17.2 Integration Testing

Test:
- Filesystem adapter and application core.
- Application core and SQLite.
- C++ IPC client and Python IPC server.
- Python Telegram service and Telegram.
- Storage manager and cache manager.

Use a fake storage backend for tests that should not require Telegram connectivity.

## 17.3 Filesystem Testing

Test actual mounted behavior:

- Listing directories.
- Opening files.
- Reading files.
- Writing files.
- Creating directories.
- Renaming files.
- Moving files.
- Deleting files.
- Large files.
- Concurrent operations.
- Unmounting during operations.

## 17.4 Failure Testing

Simulate:
- Network loss.
- Telegram authentication expiration.
- Telegram API errors.
- Disk-full conditions.
- Database corruption.
- IPC process termination.
- Application restart during upload.
- Interrupted downloads.

## 17.5 Performance Testing

Measure:
- Directory listing latency.
- Metadata lookup latency.
- Cache hit latency.
- Cache miss latency.
- Upload throughput.
- Download throughput.
- Memory consumption.
- CPU usage.
- Concurrent file operation behavior.

Do not optimize prematurely. Measure first.

---

# 18. Development Roadmap

The following milestones represent the complete product development plan.

## Milestone 1 — Filesystem Foundation

- Establish macOS-compatible filesystem backend.
- Mount a custom filesystem.
- Implement directory listing.
- Implement metadata lookup.
- Implement file reads.
- Display virtual files in Finder.

## Milestone 2 — Metadata and Filesystem Management

- Introduce SQLite.
- Implement repository layer.
- Implement inode management.
- Implement persistent directories.
- Implement file creation.
- Implement directory creation.
- Implement rename.
- Implement move.
- Implement delete.
- Implement database migrations.

## Milestone 3 — Telegram Integration

- Create Telegram application credentials.
- Authenticate through MTProto.
- Establish persistent sessions.
- Connect to a private storage channel.
- Implement upload.
- Implement download.
- Implement remote message retrieval.
- Implement remote file identification.
- Implement error handling.
- Implement IPC.

## Milestone 4 — Writable Filesystem

- Implement file creation from Finder.
- Implement file writes.
- Handle partial writes.
- Handle flush and release.
- Implement asynchronous uploads.
- Implement upload confirmation.
- Implement upload queue.
- Implement retry logic.
- Support drag-and-drop uploads.

## Milestone 5 — Remote File Retrieval

- Implement lazy downloads.
- Implement partial reads.
- Implement download queue.
- Implement download deduplication.
- Implement integrity checks.
- Implement recovery of interrupted downloads.

## Milestone 6 — Cache Engine

- Implement bounded cache.
- Implement LRU eviction.
- Implement cache metadata.
- Implement concurrent access.
- Implement atomic cache writes.
- Implement cache cleanup.
- Implement configurable cache limits.

## Milestone 7 — Reliability

- Implement persistent operation queues.
- Implement crash recovery.
- Implement network reconnection.
- Implement authentication recovery.
- Implement operation reconciliation.
- Implement safe unmounting.
- Implement filesystem consistency checks.

## Milestone 8 — Full Finder Experience

- Support file previews.
- Support directory operations.
- Support Finder metadata.
- Improve file opening behavior.
- Handle macOS sleep and wake.
- Improve mount lifecycle.
- Handle large directories.
- Improve Finder compatibility.

## Milestone 9 — Native macOS Application

- Build SwiftUI menu-bar application.
- Add authentication UI.
- Add mount/unmount controls.
- Add upload/download monitoring.
- Add cache settings.
- Add storage configuration.
- Add notifications.
- Add launch-at-login support.

## Milestone 10 — Production Readiness

- Performance optimization.
- Memory optimization.
- Security audit.
- Filesystem compatibility testing.
- Crash recovery testing.
- Installation packaging.
- Application signing and notarization.
- Documentation.
- Release automation.

---

# 19. Future Enhancements

These are optional features and must not distract from the primary product.

Potential additions:

- Multiple Telegram storage channels.
- Multiple Telegram accounts.
- Duplicate file detection.
- Content hashing.
- Full-text file search.
- File tagging.
- Storage analytics.
- File version history.
- Trash and restore.
- Background integrity verification.
- Optional local encryption.
- File sharing.
- Windows support.
- Linux support.
- Alternative storage providers.
- Storage quota monitoring.
- Bandwidth limits.
- Selective offline availability.
- User-configurable synchronization policies.

Do not implement these before the core filesystem is reliable.

---

# 20. Engineering Rules for Gemini / Antigravity

These instructions are mandatory when working on the project.

## 20.1 Understand Before Modifying

Before modifying any component:

1. Inspect the existing project structure.
2. Read relevant source files.
3. Understand existing interfaces.
4. Identify dependencies.
5. Understand the current implementation.
6. Identify potential regressions.

Do not blindly replace existing code.

## 20.2 Follow Existing Architecture

Do not introduce an alternative architecture without a clear reason.

Keep:
- Filesystem concerns in the filesystem module.
- Telegram concerns in the Telegram service.
- Database concerns in the metadata module.
- Caching concerns in the cache module.
- Business logic in the application/core layer.

Do not bypass abstractions for convenience.

## 20.3 No Monolithic Files

Avoid:
- Huge classes.
- Huge source files.
- God objects.
- Global mutable state.
- Tight coupling.
- Circular dependencies.

Split responsibilities into focused components.

However, do not create unnecessary abstractions or dozens of tiny classes without a clear purpose.

## 20.4 Production-Quality Code

Code must include:
- Clear naming.
- Appropriate const correctness.
- RAII.
- Explicit ownership.
- Error handling.
- Input validation.
- Resource cleanup.
- Thread-safety where required.
- Useful logging.
- Documentation for non-obvious behavior.

Avoid:
- Raw owning pointers.
- Unnecessary global variables.
- Silent exception swallowing.
- Hardcoded credentials.
- Unbounded queues.
- Blocking network requests in filesystem callbacks.
- Unnecessary sleeps.
- Arbitrary retry loops.
- Duplicated business logic.

## 20.5 C++ Guidelines

Prefer:
- `std::unique_ptr` for exclusive ownership.
- `std::shared_ptr` only when shared ownership is genuinely required.
- `std::optional` for optional values.
- `std::expected` where supported for error handling.
- `std::filesystem` for ordinary local filesystem operations.
- `std::chrono` for time operations.
- Standard containers and algorithms.
- Move semantics.
- RAII.
- Explicit threading and synchronization policies.

Use appropriate abstractions for FUSE C callbacks.

Do not expose FUSE-specific structures throughout the core domain model.

## 20.6 Python Guidelines

Use:
- Type hints.
- Async I/O where appropriate.
- Structured exceptions.
- Clear service boundaries.
- Dependency injection where practical.
- Proper lifecycle management.
- Explicit connection handling.

Avoid blocking the asyncio event loop.

Do not share Telegram authentication sessions across uncontrolled processes.

## 20.7 Database Guidelines

- Use prepared statements.
- Use transactions.
- Enable foreign-key enforcement.
- Introduce schema migrations.
- Avoid unnecessary database access.
- Keep transactions short.
- Never perform Telegram network operations inside database transactions.
- Design indexes based on actual access patterns.

## 20.8 Testing Before Completion

After implementing a feature:

1. Build the project.
2. Run relevant unit tests.
3. Run relevant integration tests.
4. Check compiler warnings.
5. Check error handling.
6. Verify existing functionality.
7. Document the change.

Never claim a feature works without verifying it.

If a test cannot be run, explicitly mention that limitation.

## 20.9 Dependency Management

Before introducing a dependency:
- Explain why it is required.
- Check compatibility with macOS 26 and Apple Silicon.
- Check maintenance status.
- Check licensing.
- Prefer established dependencies.
- Avoid unnecessary dependencies.

## 20.10 Architectural Decision Records

For significant architectural changes, create an ADR under:

```text
docs/decisions/
```

Document:
- Context.
- Problem.
- Alternatives.
- Decision.
- Trade-offs.
- Consequences.

Do not silently replace major architectural decisions.

---

# 21. Critical Design Constraints

These constraints are especially important.

1. Telegram is a remote storage backend, not the filesystem.
2. SQLite is responsible for the logical directory hierarchy.
3. Filesystem callbacks must not block on Telegram network operations.
4. File uploads must be asynchronous.
5. Downloads must be lazy.
6. Local caching must be bounded.
7. Metadata updates must be transactional.
8. The system must survive process restarts.
9. Remote operations must be recoverable.
10. File identity must not depend solely on filenames.
11. Telegram-specific implementation must be isolated.
12. Filesystem-specific implementation must be isolated.
13. Storage providers must be replaceable through abstractions.
14. The application must not assume Telegram files are permanently accessible.
15. Remote file deletion must never happen accidentally as a side effect of a virtual filesystem operation.
16. Never store credentials in source code.
17. Never sacrifice filesystem consistency for upload speed.
18. Do not report an upload as successful before remote confirmation.
19. Do not evict active cache files.
20. Never allow an IPC failure to corrupt the metadata database.

---

# 22. Definition of Done

The project is considered complete when the following end-to-end workflow works reliably.

1. User launches TelegramDrive.
2. Application authenticates with Telegram.
3. Application connects to the configured private storage channel.
4. Application mounts a volume in macOS.
5. TelegramDrive appears under Finder → Locations.
6. User creates a directory.
7. User drags a file into that directory.
8. The file is staged locally.
9. The upload service uploads the file to Telegram.
10. Telegram confirms the upload.
11. Metadata is persisted in SQLite.
12. User can close the application and restart it.
13. The virtual directory hierarchy remains intact.
14. User opens the file from Finder.
15. The application checks its local cache.
16. If necessary, it retrieves the file from Telegram.
17. The file opens normally in its associated macOS application.
18. Subsequent reads use the local cache.
19. Renaming and moving files do not require re-uploading their contents.
20. The application handles network failures without losing filesystem metadata or silently losing user data.

The final experience should be indistinguishable from using an ordinary mounted cloud drive for the core supported Finder operations.

---

# 23. Instructions for Starting Development

Do not attempt to implement the entire product in one operation.

Use the complete architecture and product goals as the long-term specification, but implement incrementally.

At the beginning of each development task:

1. Inspect the repository.
2. Identify the current implementation state.
3. Identify the relevant architectural modules.
4. Propose the implementation approach.
5. Identify files that need to be created or modified.
6. Explain any architectural implications.

Then implement the feature.

After implementation:
- Build.
- Test.
- Report results.
- Update relevant documentation.
- Identify unfinished work.

Do not create placeholder implementations and describe them as production-ready.

Do not skip testing merely because the implementation appears straightforward.

Do not rewrite working modules without justification.

If the existing architecture conflicts with this specification, explain the conflict before making major changes.

**The objective is to build a reliable, maintainable, extensible virtual cloud filesystem—not merely a demonstration of uploading files to Telegram.**

---

# Final Product Vision

TelegramDrive should make Telegram function as the remote storage layer of a personal cloud drive.

The user interacts with Finder.

The filesystem engine manages file operations.

The metadata layer manages the directory hierarchy.

The cache layer manages local availability.

The Telegram service manages remote storage.

All components should remain independently testable, replaceable and maintainable.

The product should be designed with the engineering quality of a real cloud-storage client, even though its initial scope is a single-user macOS application.