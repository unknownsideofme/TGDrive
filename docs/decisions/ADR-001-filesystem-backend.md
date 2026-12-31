# ADR-001: macFUSE 5.5 + FSKit Backend

## Context
TelegramDrive mounts a virtual cloud filesystem on macOS (Apple Silicon, macOS 26/27). Third-party kernel extensions (kexts) require Reduced Security on Apple Silicon.

## Alternatives
1. macFUSE legacy kext backend — blocked unless user lowers system security policy.
2. Standalone FSKit Swift extension from scratch — large macOS-specific scaffolding before validating core storage.
3. macFUSE 5.5 (`libfuse3` 3.18.3) with `-o backend=fskit` behind a thin C++ `FuseAdapter`.

## Decision
Use macFUSE 5.5 with `-o backend=fskit` and `FUSE_DARWIN_ENABLE_EXTENSIONS=0` isolated entirely inside `filesystem/`. Set `cfg->use_ino = 1` in `init` so persistent SQLite inode IDs propagate to macOS.

## Trade-offs & Consequences
- Works on Apple Silicon without disabling SIP or allowing third-party kexts; requires one-time user toggle of the macFUSE File System Extension in System Settings.
- macOS issues `SETATTR` after `mkdir`/`create`, `RENAME_EXCL` (`0x04`) on `mv`, and probes xattrs/`._*` AppleDouble files — handled inside `FuseAdapter` and `VirtualFsService`.
- Core, metadata, storage, and IPC layers have zero FUSE dependencies, so migrating to a native FSKit extension later only replaces `filesystem/`.
