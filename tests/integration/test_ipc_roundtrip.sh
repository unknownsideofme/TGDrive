#!/usr/bin/env bash
set -euo pipefail

SMOKE_BIN="${1:-build/tgdrive_ipc_smoke}"
PY_BIN="telegram-service/.venv/bin/python"
WORK_DIR="$(mktemp -d /tmp/tgd-ipc.XXXXXX)"
SERVER_PID=""

cleanup() {
    if [[ -n "${SERVER_PID}" ]] && kill -0 "${SERVER_PID}" 2>/dev/null; then
        kill "${SERVER_PID}" 2>/dev/null || true
        wait "${SERVER_PID}" 2>/dev/null || true
    fi
    rm -rf "${WORK_DIR}"
}
trap cleanup EXIT

SOCK="${WORK_DIR}/s.sock"
SRC="${WORK_DIR}/src.txt"
DST="${WORK_DIR}/dst.txt"
printf 'hello cross-language ipc 1234567890\n' > "${SRC}"

PYTHONPATH="telegram-service/src" "${PY_BIN}" - "${SOCK}" <<'PY' &
import asyncio
import signal
import sys
from pathlib import Path
from telegram_service.errors import RemoteNotFoundError
from telegram_service.ipc_server import IpcServer
from telegram_service.storage_gateway import RemoteFileInfo

class FakeGateway:
    def __init__(self) -> None:
        self.files: dict[tuple[str, str], bytes] = {}
        self.seq = 0

    async def upload(self, local_path: str, filename: str) -> RemoteFileInfo:
        data = Path(local_path).read_bytes()
        self.seq += 1
        key = ("-100999", str(self.seq))
        self.files[key] = data
        return RemoteFileInfo(key[0], key[1], f"doc-{self.seq}", len(data), 1700000000)

    async def download(self, chat_id: str, message_id: str, destination_path: str) -> int:
        key = (chat_id, message_id)
        if key not in self.files:
            raise RemoteNotFoundError("not found")
        Path(destination_path).write_bytes(self.files[key])
        return len(self.files[key])

    async def get_metadata(self, chat_id: str, message_id: str) -> RemoteFileInfo:
        key = (chat_id, message_id)
        if key not in self.files:
            raise RemoteNotFoundError("not found")
        return RemoteFileInfo(chat_id, message_id, f"doc-{message_id}", len(self.files[key]), 1700000000)

    async def exists(self, chat_id: str, message_id: str) -> bool:
        return (chat_id, message_id) in self.files

async def main() -> None:
    server = IpcServer(sys.argv[1], FakeGateway())
    await server.start()
    stop = asyncio.Event()
    loop = asyncio.get_running_loop()
    for sig in (signal.SIGINT, signal.SIGTERM):
        loop.add_signal_handler(sig, stop.set)
    await stop.wait()
    await server.stop()

asyncio.run(main())
PY
SERVER_PID=$!

for _ in $(seq 1 40); do
    if [[ -S "${SOCK}" ]]; then
        break
    fi
    sleep 0.1
done

test -S "${SOCK}"
"${SMOKE_BIN}" "${SOCK}" "${SRC}" "${DST}"
