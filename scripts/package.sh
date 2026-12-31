#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
DIST_DIR="${ROOT_DIR}/dist"
APP_BUNDLE="${DIST_DIR}/TelegramDrive.app"
CONTENTS="${APP_BUNDLE}/Contents"
MACOS_DIR="${CONTENTS}/MacOS"
HELPERS_DIR="${CONTENTS}/Helpers"
PY_BUILD="${ROOT_DIR}/build-pyinstaller"
STAGE_DIR="${DIST_DIR}/TelegramDrive"
ZIP_ARCHIVE="${DIST_DIR}/TelegramDrive-macos-arm64.zip"
VERSION="0.1.0"

echo "1/5 Building Release C++ engine..."
cmake -S "${ROOT_DIR}" -B "${ROOT_DIR}/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "${ROOT_DIR}/build" --target telegram_drive -j

echo "2/5 Freezing Python Telethon service into standalone binary..."
rm -rf "${PY_BUILD}" "${APP_BUNDLE}" "${STAGE_DIR}"
mkdir -p "${MACOS_DIR}" "${HELPERS_DIR}" "${STAGE_DIR}"
"${ROOT_DIR}/telegram-service/.venv/bin/pyinstaller" \
    --onefile \
    --clean \
    --name tgdrive-service \
    --paths "${ROOT_DIR}/telegram-service/src" \
    --distpath "${HELPERS_DIR}" \
    --workpath "${PY_BUILD}/work" \
    --specpath "${PY_BUILD}" \
    "${ROOT_DIR}/telegram-service/entry.py"

echo "3/5 Building Release SwiftUI app..."
swift build --package-path "${ROOT_DIR}/macos-app" -c release --product TelegramDriveApp
SWIFT_BIN="$(swift build --package-path "${ROOT_DIR}/macos-app" -c release --show-bin-path)/TelegramDriveApp"

echo "4/5 Assembling TelegramDrive.app bundle..."
cp "${SWIFT_BIN}" "${MACOS_DIR}/TelegramDriveApp"
cp "${ROOT_DIR}/build/telegram_drive" "${HELPERS_DIR}/telegram_drive"
chmod 755 "${MACOS_DIR}/TelegramDriveApp" "${HELPERS_DIR}/telegram_drive" "${HELPERS_DIR}/tgdrive-service"

cat <<PLIST > "${CONTENTS}/Info.plist"
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleDevelopmentRegion</key>
    <string>en</string>
    <key>CFBundleExecutable</key>
    <string>TelegramDriveApp</string>
    <key>CFBundleIdentifier</key>
    <string>com.telegramdrive.app</string>
    <key>CFBundleInfoDictionaryVersion</key>
    <string>6.0</string>
    <key>CFBundleName</key>
    <string>TelegramDrive</string>
    <key>CFBundleDisplayName</key>
    <string>TelegramDrive</string>
    <key>CFBundlePackageType</key>
    <string>APPL</string>
    <key>CFBundleShortVersionString</key>
    <string>${VERSION}</string>
    <key>CFBundleVersion</key>
    <string>1</string>
    <key>LSMinimumSystemVersion</key>
    <string>14.0</string>
    <key>NSHighResolutionCapable</key>
    <true/>
</dict>
</plist>
PLIST

# Ad-hoc sign so macOS treats the assembled bundle consistently on arm64
codesign --force --deep --sign - "${APP_BUNDLE}"

cat <<'TXT' > "${STAGE_DIR}/INSTALL.txt"
TelegramDrive (macOS Apple Silicon)
===================================

Prerequisites (one time):
  1. Install macFUSE 5.x (https://macfuse.github.io/).
  2. Enable BOTH "macFUSE" and "macFUSE (local)" in:
     System Settings -> General -> Login Items & Extensions -> File System Extensions
  3. If macOS Gatekeeper blocks the unsigned app after downloading, run once:
     xattr -dr com.apple.quarantine TelegramDrive.app

Run:
  Drag TelegramDrive.app to Applications (optional) and double-click it.
  - Click Mount (first time asks for API ID, API Hash, phone/OTP, and TG_DRIVE channel)
  - Click Unmount to eject and stop background services
  - Click Status to refresh upload/cache/mount status

No git clone, Python, Homebrew, or compiler is needed.
TXT

echo "5/5 Creating distributable archive ${ZIP_ARCHIVE}..."
cp -R "${APP_BUNDLE}" "${STAGE_DIR}/TelegramDrive.app"
rm -f "${ZIP_ARCHIVE}"
ditto -c -k --norsrc --keepParent "${STAGE_DIR}" "${ZIP_ARCHIVE}"
rm -rf "${PY_BUILD}" "${STAGE_DIR}"

echo ""
echo "PASS: standalone app ready:"
ls -lh "${APP_BUNDLE}" "${ZIP_ARCHIVE}"
