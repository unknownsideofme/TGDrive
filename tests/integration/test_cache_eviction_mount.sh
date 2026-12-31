#!/usr/bin/env bash
set -euo pipefail

BIN="${1:-build/telegram_drive}"
PY_BIN="telegram-service/.venv/bin/python"
FUSE_OPTS="${TGDRIVE_FUSE_OPTIONS:-backend=fskit,volname=TelegramDrive}"
WORK_DIR="$(mktemp -d /tmp/tgd-m6.XXXXXX)"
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

mount_fs() {
    "${BIN}" --db "${DB_PATH}" --staging "${STAGING_DIR}" --socket "${SOCK_PATH}" --max-cache-bytes 60 \
        -f -o "${FUSE_OPTS}" "${MOUNT_DIR}" &
    FS_PID=$!
    for _ in $(seq 1 50); do
        is_mounted && return 0
        if ! kill -0 "${FS_PID}" 2>/dev/null; then
            echo "FAIL: telegram_drive exited before mounting"
            return 1
        fi
        sleep 0.2
    done
    echo "FAIL: filesystem did not mount within timeout"
    return 1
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
import shutil
import signal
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
        return RemoteFileInfo("-100888", str(self.seq), f"doc-{self.seq}", dst.stat().st_size, 1700000000)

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

mount_fs
printf 'AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA' > "${MOUNT_DIR}/one.bin"
for _ in $(seq 1 30); do
    ST="$(sqlite3 "${DB_PATH}" "SELECT remote_status FROM files WHERE name = 'one.bin';")"
    [[ "${ST}" == "UPLOADED" ]] && break
    sleep 0.1
done
sleep 1.1

printf 'BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB' > "${MOUNT_DIR}/two.bin"
for _ in $(seq 1 30); do
    ST="$(sqlite3 "${DB_PATH}" "SELECT remote_status FROM files WHERE name = 'two.bin';")"
    [[ "${ST}" == "UPLOADED" ]] && break
    sleep 0.1
done
sleep 0.2

ID1="$(sqlite3 "${DB_PATH}" "SELECT id FROM files WHERE name = 'one.bin';")"
ID2="$(sqlite3 "${DB_PATH}" "SELECT id FROM files WHERE name = 'two.bin';")"
test ! -e "${STAGING_DIR}/${ID1}"
test -e "${STAGING_DIR}/${ID2}"
echo "PASS: LRU eviction dropped one.bin while keeping two.bin"

# Remount to bypass macOS kernel page cache and force real lazy download from remote IPC
unmount_fs
mount_fs
test "$(cat "${MOUNT_DIR}/one.bin")" = "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA"
test -e "${STAGING_DIR}/${ID1}"
test ! -e "${STAGING_DIR}/${ID2}"
echo "PASS: evicted file re-downloaded lazily and cache stayed bounded"
unmount_fs
