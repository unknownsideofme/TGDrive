#!/usr/bin/env bash
set -euo pipefail

BIN="${1:-build/telegram_drive}"
FUSE_OPTS="${TGDRIVE_FUSE_OPTIONS:-backend=fskit,volname=TelegramDrive}"
WORK_DIR="$(mktemp -d "${TMPDIR%/}/tgdrive-m2.XXXXXX")"
WORK_DIR="$(cd "${WORK_DIR}" && pwd -P)"
DB_PATH="${WORK_DIR}/metadata.db"
MOUNT_DIR="${WORK_DIR}/mnt"
mkdir -p "${MOUNT_DIR}"
FS_PID=""

is_mounted() {
    mount | grep -qF " on ${MOUNT_DIR} "
}

unmount_fs() {
    if is_mounted; then
        umount "${MOUNT_DIR}" 2>/dev/null || diskutil unmount force "${MOUNT_DIR}" 2>/dev/null || true
    fi
    if [[ -n "${FS_PID}" ]] && kill -0 "${FS_PID}" 2>/dev/null; then
        wait "${FS_PID}" 2>/dev/null || kill "${FS_PID}" 2>/dev/null || true
    fi
    FS_PID=""
}

cleanup() {
    unmount_fs
    rm -rf "${WORK_DIR}"
}
trap cleanup EXIT

mount_fs() {
    "${BIN}" --db "${DB_PATH}" -f -o "${FUSE_OPTS}" "${MOUNT_DIR}" &
    FS_PID=$!
    for _ in $(seq 1 50); do
        if is_mounted; then
            return 0
        fi
        if ! kill -0 "${FS_PID}" 2>/dev/null; then
            echo "FAIL: telegram_drive exited before mounting"
            return 1
        fi
        sleep 0.2
    done
    echo "FAIL: filesystem did not mount within timeout"
    return 1
}

echo "Mount #1: creating hierarchy..."
mount_fs
mkdir "${MOUNT_DIR}/Docs"
mkdir "${MOUNT_DIR}/Archive"
touch "${MOUNT_DIR}/Docs/notes.txt"
touch "${MOUNT_DIR}/Docs/temp.txt"

ORIG_INODE="$(stat -f '%i' "${MOUNT_DIR}/Docs/notes.txt")"
mv "${MOUNT_DIR}/Docs/notes.txt" "${MOUNT_DIR}/Archive/renamed.txt"
MOVED_INODE="$(stat -f '%i' "${MOUNT_DIR}/Archive/renamed.txt")"
test "${ORIG_INODE}" = "${MOVED_INODE}"

if rmdir "${MOUNT_DIR}/Docs" 2>/dev/null; then
    echo "FAIL: rmdir succeeded on non-empty directory"
    exit 1
fi

rm "${MOUNT_DIR}/Docs/temp.txt"
rmdir "${MOUNT_DIR}/Docs"
unmount_fs
echo "PASS: mount #1 mutations and clean unmount"

echo "Mount #2: verifying persistence across restart..."
mount_fs
test -d "${MOUNT_DIR}/Archive"
test -f "${MOUNT_DIR}/Archive/renamed.txt"
test ! -e "${MOUNT_DIR}/Docs"
REMOUNTED_INODE="$(stat -f '%i' "${MOUNT_DIR}/Archive/renamed.txt")"
test "${ORIG_INODE}" = "${REMOUNTED_INODE}"
unmount_fs

# Confirm soft-deleted row is still retained in SQLite
DELETED_COUNT="$(sqlite3 "${DB_PATH}" "SELECT COUNT(*) FROM files WHERE name = 'temp.txt' AND deleted_at IS NOT NULL;")"
test "${DELETED_COUNT}" = "1"
echo "PASS: mount #2 persistence, inode stability, and soft delete verified"
