#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P)"
DIST_DIR="${ROOT_DIR}/dist"
BUNDLE_DIR="${DIST_DIR}/TelegramDrive"
PY_BUILD="${ROOT_DIR}/build-pyinstaller"
ARCHIVE="${DIST_DIR}/TelegramDrive-macos-arm64.tar.gz"

echo "1/4 Building Release C++ engine..."
cmake -S "${ROOT_DIR}" -B "${ROOT_DIR}/build" -DCMAKE_BUILD_TYPE=Release
cmake --build "${ROOT_DIR}/build" --target telegram_drive -j

echo "2/4 Freezing Python Telethon service into standalone binary..."
rm -rf "${PY_BUILD}" "${BUNDLE_DIR}"
mkdir -p "${BUNDLE_DIR}"
"${ROOT_DIR}/telegram-service/.venv/bin/pyinstaller" \
    --onefile \
    --clean \
    --name tgdrive-service \
    --paths "${ROOT_DIR}/telegram-service/src" \
    --distpath "${BUNDLE_DIR}" \
    --workpath "${PY_BUILD}/work" \
    --specpath "${PY_BUILD}" \
    "${ROOT_DIR}/telegram-service/entry.py"

echo "3/4 Assembling standalone bundle..."
cp "${ROOT_DIR}/build/telegram_drive" "${BUNDLE_DIR}/telegram_drive"
cp "${ROOT_DIR}/tgdrive" "${BUNDLE_DIR}/tgdrive"
chmod 755 "${BUNDLE_DIR}/tgdrive" "${BUNDLE_DIR}/telegram_drive" "${BUNDLE_DIR}/tgdrive-service"

cat <<'TXT' > "${BUNDLE_DIR}/INSTALL.txt"
TelegramDrive (macOS Apple Silicon)
===================================

Prerequisites (one time):
  1. Install macFUSE 5.x (https://macfuse.github.io/).
  2. Enable BOTH "macFUSE" and "macFUSE (local)" in:
     System Settings -> General -> Login Items & Extensions -> File System Extensions
  3. If macOS Gatekeeper blocks downloaded unsigned binaries, run once:
     xattr -dr com.apple.quarantine .

Run:
  ./tgdrive              # Configure once (API ID/Hash/TG_DRIVE + OTP), mount in background, exit
  ./tgdrive status       # Check mount, service, and upload status
  ./tgdrive stop         # Unmount and stop background daemons
  ./tgdrive reset-creds  # Clear saved macOS Keychain credentials

No git clone, Python, Homebrew, or compiler is needed.
TXT

echo "4/4 Creating archive ${ARCHIVE}..."
tar -czf "${ARCHIVE}" -C "${DIST_DIR}" TelegramDrive
rm -rf "${PY_BUILD}"

echo ""
echo "PASS: standalone bundle ready:"
ls -lh "${BUNDLE_DIR}" "${ARCHIVE}"
