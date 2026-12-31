#!/usr/bin/env bash
set -euo pipefail

BIN="${1:-build/telegram_drive}"
PY_BIN="telegram-service/.venv/bin/python"
FUSE_OPTS="${TGDRIVE_FUSE_OPTIONS:-backend=fskit,volname=TelegramDrive}"
WORK_DIR="$(mktemp -d /tmp/tgd-m4.XXXXXX)"
WORK_DIR="$(cd "${WORK_DIR}" && pwd -P)"
DB_PATH="${WORK_DIR}/metadata.db"
STAGING_DIR="${WORK_DIR}/staging"
SOCK_PATH="${WORK_DIR}/s.sock"
MOUNT_DIR="${WORK_DIR}/mnt"
REMOTE_DIR="${WORK_DIR}/remote"
mkdir -p "${MOUNT_DIR}" "${REMOTE_DIR}"
FS_PID=""
SRV_PID=""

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
    if [[ -n "${SRV_PID}" ]] && kill -0 "${SRV_PID}" 2>/dev/null; then
        kill "${SRV_PID}" 2>/dev/null || true
        wait "${SRV_PID}" 2>/dev/null || true
    fi
    rm -rf "${WORK_DIR}"
}
trap cleanup EXIT

PYTHONPATH="telegram-service/src" "${PY_BIN}" - "${SOCK_PATH}" "${REMOTE_DIR}" <<'PY' &
import asyncio
import signal
import shutil
import sys
from pathlib import Path
from telegram_service.errors import RemoteNotFoundError
from telegram_service.ipc_server import IpcServer
from telegram_service.storage_gateway import RemoteFileInfo

class DiskFakeGateway:
    def __init__(self, root: Path) -> None:
        self.root = root
        self.seq = 0

    async def upload(self, local_path: str, filename: str) -> RemoteFileInfo:
        self.seq += 1
        dst = self.root / f"{self.seq}"
        shutil.copy2(local_path, dst)
        return RemoteFileInfo("-100555", str(self.seq), f"doc-{self.seq}", dst.stat().st_size, 1700000000)

    async def download(self, chat_id: str, message_id: str, destination_path: str) -> int:
        src = self.root / message_id
        if not src.exists():
            raise RemoteNotFoundError("not found")
        shutil.copy2(src, destination_path)
        return src.stat().st_size

    async def get_metadata(self, chat_id: str, message_id: str) -> RemoteFileInfo:
        src = self.root / message_id
        if not src.exists():
            raise RemoteNotFoundError("not found")
        return RemoteFileInfo(chat_id, message_id, f"doc-{message_id}", src.stat().st_size, 1700000000)

    async def exists(self, chat_id: str, message_id: str) -> bool:
        return (self.root / message_id).exists()

async def main() -> None:
    server = IpcServer(sys.argv[1], DiskFakeGateway(Path(sys.argv[2])))
    await server.start()
    stop = asyncio.Event()
    loop = asyncio.get_running_loop()
    for sig in (signal.SIGINT, signal.SIGTERM):
        loop.add_signal_handler(sig, stop.set)
    await stop.wait()
    await server.stop()

asyncio.run(main())
PY
SRV_PID=$!

for _ in $(seq 1 40); do
    [[ -S "${SOCK_PATH}" ]] && break
    sleep 0.1
done
test -S "${SOCK_PATH}"

mount_fs() {
    "${BIN}" --db "${DB_PATH}" --staging "${STAGING_DIR}" --socket "${SOCK_PATH}" -f -o "${FUSE_OPTS}" "${MOUNT_DIR}" &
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

echo "Mount #1: writing files via FSKit..."
mount_fs
mkdir "${MOUNT_DIR}/Docs"
printf 'hello writable telegram drive!\n' > "${MOUNT_DIR}/Docs/hello.txt"
test "$(cat "${MOUNT_DIR}/Docs/hello.txt")" = "hello writable telegram drive!"
EXPECTED_SHA="$(shasum -a 256 "${MOUNT_DIR}/Docs/hello.txt" | awk '{print $1}')"

# Unmount waits for UploadManager::waitForIdle()
unmount_fs
echo "PASS: mount #1 write, local read, and clean unmount"

ROW="$(sqlite3 -separator '|' "${DB_PATH}" "SELECT remote_status, telegram_chat_id, telegram_message_id, sha256, size FROM files WHERE name = 'hello.txt' AND deleted_at IS NULL;")"
echo "SQLite row: ${ROW}"
IFS='|' read -r STATUS CHAT_ID MSG_ID DB_SHA DB_SIZE <<< "${ROW}"
test "${STATUS}" = "UPLOADED"
test "${CHAT_ID}" = "-100555"
test "${MSG_ID}" -ge 1
test "${DB_SHA}" = "${EXPECTED_SHA}"
test "${DB_SIZE}" = "31"
echo "Remote uploads created: $(ls -1 "${REMOTE_DIR}" | tr '\n' ' ')"
cmp -s "${REMOTE_DIR}/${MSG_ID}" <(printf 'hello writable telegram drive!\n')

echo "Mount #2: verifying persisted content after remount..."
mount_fs
test "$(cat "${MOUNT_DIR}/Docs/hello.txt")" = "hello writable telegram drive!"
unmount_fs
echo "PASS: Milestone 4 live writable mount + async upload + SQLite commit verified"
