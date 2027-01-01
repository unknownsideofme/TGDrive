<p align="center">
  <img src="./tgdrive-logo-animated-v2.svg" alt="TGDrive animated logo" width="440" />
</p>

<h1 align="center">TelegramDrive (TGDrive)</h1>

<p align="center">
  <img src="./tgdrive-icon-animated.svg" alt="TGDrive animated icon (SVG)" width="56" />
  &nbsp;&nbsp;
  <img src="./tgdrive-icon.ico" alt="TGDrive icon (ICO)" width="56" />
</p>

<p align="center">
  A macOS virtual cloud filesystem backed by a private Telegram channel or group, mounted directly under <strong>Finder → Locations</strong> via macFUSE 5 (<code>backend=fskit,local</code>).
</p>

## Quick Start (Prebuilt macOS Apple Silicon App)
1. Install [macFUSE 5.x](https://macfuse.github.io/).
2. Enable **both** `macFUSE` and `macFUSE (local)` in **System Settings → General → Login Items & Extensions → File System Extensions**.
3. Download `TGDrive-macos-arm64.dmg` from [GitHub Releases](https://github.com/unknownsideofme/TGDrive/releases), drag **TGDrive.app** to **Applications**, and (because releases are currently ad-hoc signed) run once:
   ```bash
   xattr -dr com.apple.quarantine /Applications/TGDrive.app
   ```
4. Launch **TGDrive.app** and click **Mount**. On first run, the setup wizard asks for your `TG_API_ID` / `TG_API_HASH` (from [my.telegram.org](https://my.telegram.org)), phone + OTP (and 2FA if enabled), and either auto-creates a private `TG_DRIVE` channel or accepts a custom group/channel ID.

## CLI Launcher (Source Checkout)
```bash
./tgdrive              # Configure once, mount in background, exit
./tgdrive status       # Show mount, service, and SQLite queue counts
./tgdrive stop         # Unmount and stop background daemons
./tgdrive reset-creds  # Clear saved Keychain credentials
```

## Build, Test & Package from Source
```bash
./scripts/build.sh     # Build C++ engine, run CTest + pytest, build SwiftUI app
./scripts/coverage.sh  # Measure C++ (llvm-cov) and Python (pytest-cov) coverage
./scripts/package.sh   # Build dist/TGDrive.app, TGDrive-macos-arm64.dmg, and .zip
```

## Assets & Icons
| Asset | Purpose |
|---|---|
| [`tgdrive-logo-animated-v2.svg`](./tgdrive-logo-animated-v2.svg) | Animated dark banner logo |
| [`tgdrive-logo-dark.svg`](./tgdrive-logo-dark.svg) | Static dark banner logo |
| [`tgdrive-icon-animated.svg`](./tgdrive-icon-animated.svg) | Animated scalable vector app icon |
| [`tgdrive-icon.svg`](./tgdrive-icon.svg) | Static scalable vector app icon |
| [`tgdrive-icon.ico`](./tgdrive-icon.ico) | Windows / multi-size raster icon |
| [`tgdrive.icns`](./tgdrive.icns) | macOS app bundle icon (generated from `tgdrive-icon.ico`) |

## Known Limitations
- **Symlinks are local-only:** stored in SQLite v5 and not synced to Telegram.
- **No E2E encryption:** files in standard private Telegram channels/groups are subject to Telegram's cloud storage and rate-limit policies.
- **Large tiny-file trees:** zip folders containing `node_modules`/`.venv` before copying to avoid Telegram message rate limits.
- **Platform:** Apple Silicon (`arm64`) currently; Windows support is tracked in issues #5–#10.

## Documentation
- [Architecture](docs/architecture.md) · [Database Schema](docs/database-schema.md) · [IPC Protocol](docs/ipc-protocol.md) · [Security](docs/security.md)
- ADRs: [ADR-001](docs/decisions/ADR-001-filesystem-backend.md) · [ADR-002](docs/decisions/ADR-002-telegram-integration.md) · [ADR-003](docs/decisions/ADR-003-cache-design.md)

## License
[MIT](LICENSE)
