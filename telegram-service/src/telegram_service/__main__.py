"""CLI entrypoint for the TelegramDrive Telethon IPC service."""

from __future__ import annotations

import asyncio
import os
import signal
import sys

from telethon import TelegramClient

from .config import ServiceConfig
from .ipc_server import IpcServer
from .telethon_gateway import TelethonGateway


async def _run() -> None:
    config = ServiceConfig.from_env()
    session_dir = os.path.dirname(config.session_path)
    if session_dir:
        os.makedirs(session_dir, mode=0o700, exist_ok=True)

    old_umask = os.umask(0o077)
    try:
        client = TelegramClient(config.session_path, config.api_id, config.api_hash)
        await client.start()
        for suffix in ("", "-journal", "-wal", "-shm"):
            candidate = config.session_path + suffix
            if os.path.exists(candidate):
                os.chmod(candidate, 0o600)
    finally:
        os.umask(old_umask)

    gateway = TelethonGateway(client, config.storage_channel)
    server = IpcServer(config.socket_path, gateway)
    await server.start()

    stop_event = asyncio.Event()
    loop = asyncio.get_running_loop()
    for sig in (signal.SIGINT, signal.SIGTERM):
        loop.add_signal_handler(sig, stop_event.set)

    try:
        await stop_event.wait()
    finally:
        await server.stop()
        await client.disconnect()


def main() -> None:
    try:
        asyncio.run(_run())
    except ValueError as exc:
        print(f"Configuration error: {exc}", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
