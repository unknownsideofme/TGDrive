#!/usr/bin/env bash
set -euo pipefail

BIN="${1:-build/telegram_drive}"
FUSE_OPTS="${TGDRIVE_FUSE_OPTIONS:-ro,backend=fskit,volname=TelegramDrive}"
RAW_MOUNT_DIR="$(mktemp -d "${TMPDIR%/}/tgdrive-mount.XXXXXX")"
MOUNT_DIR="$(cd "${RAW_MOUNT_DIR}" && pwd -P)"
FS_PID=""

is_mounted() {
    mount | grep -qF " on ${MOUNT_DIR} "
}

cleanup() {
    if is_mounted; then
        umount "${MOUNT_DIR}" 2>/dev/null || diskutil unmount force "${MOUNT_DIR}" 2>/dev/null || true
    fi
    if [[ -n "${FS_PID}" ]] && kill -0 "${FS_PID}" 2>/dev/null; then
        kill "${FS_PID}" 2>/dev/null || true
        wait "${FS_PID}" 2>/dev/null || true
    fi
    rmdir "${MOUNT_DIR}" 2>/dev/null || true
}
trap cleanup EXIT

echo "Mounting ${BIN} (-o ${FUSE_OPTS}) at ${MOUNT_DIR}..."
"${BIN}" -f -o "${FUSE_OPTS}" "${MOUNT_DIR}" &
FS_PID=$!

for _ in $(seq 1 50); do
    if is_mounted; then
        break
    fi
    if ! kill -0 "${FS_PID}" 2>/dev/null; then
        echo "FAIL: telegram_drive exited before mounting"
        exit 1
    fi
    sleep 0.2
done

if ! is_mounted; then
    echo "FAIL: filesystem did not mount within timeout"
    exit 1
fi

echo "PASS: mounted"
ls -la "${MOUNT_DIR}"
test "$(cat "${MOUNT_DIR}/README.txt")" = "TelegramDrive Milestone 1: read-only virtual filesystem via macFUSE."
test -f "${MOUNT_DIR}/Documents/Welcome.txt"
test -f "${MOUNT_DIR}/Projects/TelegramDrive/notes.txt"
test -d "${MOUNT_DIR}/Images"

# Verify offset read via dd
SLICE="$(dd if="${MOUNT_DIR}/README.txt" bs=1 skip=14 count=11 2>/dev/null)"
test "${SLICE}" = "Milestone 1"

# Verify missing path returns error
if cat "${MOUNT_DIR}/does-not-exist" 2>/dev/null; then
    echo "FAIL: missing path unexpectedly succeeded"
    exit 1
fi

# Verify read-only enforcement
if touch "${MOUNT_DIR}/should-fail.txt" 2>/dev/null; then
    echo "FAIL: write unexpectedly succeeded on read-only mount"
    exit 1
fi

echo "PASS: all POSIX read/list/offset/ro checks passed"
umount "${MOUNT_DIR}"
wait "${FS_PID}"
FS_PID=""
echo "PASS: unmounted cleanly"
