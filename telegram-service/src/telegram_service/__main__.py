"""CLI entrypoint for the TelegramDrive Telethon IPC service."""

from __future__ import annotations

import asyncio
import json
import os
import signal
import sys

from telethon import TelegramClient
from telethon.errors import (
    FloodWaitError,
    PasswordHashInvalidError,
    PhoneCodeExpiredError,
    PhoneCodeInvalidError,
    PhoneNumberInvalidError,
    SessionPasswordNeededError,
)
from telethon.tl.functions.channels import CreateChannelRequest

from .config import ServiceConfig
from .ipc_server import IpcServer
from .telethon_gateway import TelethonGateway


def _load_auth_env() -> tuple[int, str, str]:
    raw_api_id = os.environ.get("TG_API_ID", "").strip()
    api_hash = os.environ.get("TG_API_HASH", "").strip()
    session_path = os.environ.get(
        "TG_SESSION_PATH",
        os.path.expanduser("~/.telegram_drive/telegram.session"),
    ).strip()
    if not raw_api_id.isdigit():
        raise ValueError("TG_API_ID must be set to a numeric Telegram API ID")
    if not api_hash:
        raise ValueError("TG_API_HASH must be set")
    return int(raw_api_id), api_hash, session_path


def _harden_session_permissions(session_path: str) -> None:
    if sys.platform == "win32":
        return
    for suffix in ("", "-journal", "-wal", "-shm"):
        candidate = session_path + suffix
        if os.path.exists(candidate):
            os.chmod(candidate, 0o600)


def _create_client(session_path: str, api_id: int, api_hash: str) -> TelegramClient:
    session_dir = os.path.dirname(session_path)
    if session_dir:
        os.makedirs(session_dir, mode=0o700, exist_ok=True)
    return TelegramClient(session_path, api_id, api_hash)


async def _start_client(session_path: str, api_id: int, api_hash: str) -> TelegramClient:
    old_umask = os.umask(0o077)
    try:
        client = _create_client(session_path, api_id, api_hash)
        await client.start()
        _harden_session_permissions(session_path)
        return client
    finally:
        os.umask(old_umask)


def _emit_json(payload: dict[str, object]) -> None:
    print(json.dumps(payload))


async def _run_login_only() -> None:
    api_id, api_hash, session_path = _load_auth_env()
    client = await _start_client(session_path, api_id, api_hash)
    await client.disconnect()


async def _run_auth_request_code() -> None:
    api_id, api_hash, session_path = _load_auth_env()
    phone = os.environ.get("TG_PHONE", "").strip()
    if not phone:
        raise ValueError("TG_PHONE must be set (include country code, e.g. +14155550100)")

    old_umask = os.umask(0o077)
    try:
        client = _create_client(session_path, api_id, api_hash)
        await client.connect()
        try:
            if await client.is_user_authorized():
                _harden_session_permissions(session_path)
                _emit_json({"status": "already_authorized"})
                return
            sent = await client.send_code_request(phone)
            _harden_session_permissions(session_path)
            _emit_json({"status": "code_sent", "phone_code_hash": sent.phone_code_hash})
        finally:
            await client.disconnect()
    finally:
        os.umask(old_umask)


async def _run_auth_sign_in() -> None:
    api_id, api_hash, session_path = _load_auth_env()
    phone = os.environ.get("TG_PHONE", "").strip()
    code = os.environ.get("TG_CODE", "").strip()
    phone_code_hash = os.environ.get("TG_PHONE_CODE_HASH", "").strip()
    password = os.environ.get("TG_PASSWORD", "")

    if not phone:
        raise ValueError("TG_PHONE must be set")
    if not password and (not code or not phone_code_hash):
        raise ValueError("TG_CODE and TG_PHONE_CODE_HASH must be set")

    old_umask = os.umask(0o077)
    try:
        client = _create_client(session_path, api_id, api_hash)
        await client.connect()
        try:
            if await client.is_user_authorized():
                _harden_session_permissions(session_path)
                _emit_json({"status": "authorized"})
                return
            try:
                if password:
                    await client.sign_in(password=password)
                else:
                    await client.sign_in(phone=phone, code=code, phone_code_hash=phone_code_hash)
            except SessionPasswordNeededError:
                _harden_session_permissions(session_path)
                _emit_json({"status": "password_needed"})
                return
            _harden_session_permissions(session_path)
            _emit_json({"status": "authorized"})
        finally:
            await client.disconnect()
    finally:
        os.umask(old_umask)


async def _run_ensure_tg_drive() -> None:
    api_id, api_hash, session_path = _load_auth_env()
    client = await _start_client(session_path, api_id, api_hash)
    try:
        async for dialog in client.iter_dialogs():
            if (dialog.is_channel or dialog.is_group) and dialog.name == "TG_DRIVE":
                print(f"Found existing private storage TG_DRIVE ({dialog.id}).", file=sys.stderr)
                print(dialog.id)
                return
        result = await client(CreateChannelRequest(
            title="TG_DRIVE",
            about="TelegramDrive virtual cloud storage",
            megagroup=False,
        ))
        chat = result.chats[0]
        peer_id = f"-100{chat.id}"
        print(f"Created new private channel TG_DRIVE ({peer_id}).", file=sys.stderr)
        print(peer_id)
    finally:
        await client.disconnect()


async def _run_server() -> None:
    config = ServiceConfig.from_env()
    client = await _start_client(config.session_path, config.api_id, config.api_hash)

    gateway = TelethonGateway(client, config.storage_channel)
    server = IpcServer(config.socket_path, gateway)
    await server.start()

    stop_event = asyncio.Event()
    loop = asyncio.get_running_loop()
    if sys.platform != "win32":
        for sig in (signal.SIGINT, signal.SIGTERM):
            loop.add_signal_handler(sig, stop_event.set)
    else:
        for sig in (signal.SIGINT, signal.SIGTERM):
            signal.signal(sig, lambda *_: loop.call_soon_threadsafe(stop_event.set))

    try:
        await stop_event.wait()
    finally:
        await server.stop()
        await client.disconnect()


def main() -> None:
    mode = sys.argv[1] if len(sys.argv) > 1 else ""
    try:
        if mode == "--login-only":
            asyncio.run(_run_login_only())
        elif mode == "--auth-request-code":
            asyncio.run(_run_auth_request_code())
        elif mode == "--auth-sign-in":
            asyncio.run(_run_auth_sign_in())
        elif mode == "--ensure-tg-drive":
            asyncio.run(_run_ensure_tg_drive())
        elif mode in ("", "--serve"):
            asyncio.run(_run_server())
        else:
            print(
                "Usage: tgdrive-service [--serve|--login-only|--auth-request-code|--auth-sign-in|--ensure-tg-drive]",
                file=sys.stderr,
            )
            sys.exit(2)
    except ValueError as exc:
        print(f"Configuration error: {exc}", file=sys.stderr)
        sys.exit(1)
    except PhoneNumberInvalidError:
        print("Invalid phone number. Include country code (e.g. +14155550100).", file=sys.stderr)
        sys.exit(1)
    except PhoneCodeInvalidError:
        print("Invalid verification code. Please check the code and try again.", file=sys.stderr)
        sys.exit(1)
    except PhoneCodeExpiredError:
        print("Verification code expired. Request a new code.", file=sys.stderr)
        sys.exit(1)
    except PasswordHashInvalidError:
        print("Incorrect Telegram 2FA password.", file=sys.stderr)
        sys.exit(1)
    except FloodWaitError as exc:
        print(f"Telegram rate limit hit. Wait {exc.seconds}s and try again.", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
