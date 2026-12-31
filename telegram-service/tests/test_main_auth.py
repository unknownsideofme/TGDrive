from __future__ import annotations

import asyncio
import json
import sys
from types import SimpleNamespace

import pytest
from telethon.errors import PhoneCodeInvalidError, SessionPasswordNeededError

from telegram_service import __main__ as main_mod


class _FakeAuthClient:
    def __init__(self, *, authorized: bool = False, need_password: bool = False, bad_code: bool = False):
        self._authorized = authorized
        self._need_password = need_password
        self._bad_code = bad_code
        self.disconnected = False
        self.calls: list[tuple[str, dict]] = []

    async def connect(self) -> None:
        self.calls.append(("connect", {}))

    async def disconnect(self) -> None:
        self.disconnected = True

    async def is_user_authorized(self) -> bool:
        return self._authorized

    async def send_code_request(self, phone: str):
        self.calls.append(("send_code_request", {"phone": phone}))
        return SimpleNamespace(phone_code_hash="hash-123")

    async def sign_in(self, **kwargs):
        self.calls.append(("sign_in", kwargs))
        if "password" in kwargs:
            self._authorized = True
            return
        if self._bad_code:
            raise PhoneCodeInvalidError(request=None)
        if self._need_password:
            raise SessionPasswordNeededError(request=None)
        self._authorized = True


def _base_env(monkeypatch: pytest.MonkeyPatch, tmp_path) -> None:
    monkeypatch.setenv("TG_API_ID", "12345")
    monkeypatch.setenv("TG_API_HASH", "secret-hash")
    monkeypatch.setenv("TG_SESSION_PATH", str(tmp_path / "telegram.session"))
    monkeypatch.setenv("TG_PHONE", "+14155550100")


def test_auth_request_code_emits_hash_json(monkeypatch, tmp_path, capsys):
    _base_env(monkeypatch, tmp_path)
    fake = _FakeAuthClient()
    monkeypatch.setattr(main_mod, "_create_client", lambda *a: fake)
    asyncio.run(main_mod._run_auth_request_code())
    assert fake.disconnected
    out = json.loads(capsys.readouterr().out)
    assert out == {"status": "code_sent", "phone_code_hash": "hash-123"}


def test_auth_request_code_short_circuits_when_authorized(monkeypatch, tmp_path, capsys):
    _base_env(monkeypatch, tmp_path)
    fake = _FakeAuthClient(authorized=True)
    monkeypatch.setattr(main_mod, "_create_client", lambda *a: fake)
    asyncio.run(main_mod._run_auth_request_code())
    assert json.loads(capsys.readouterr().out) == {"status": "already_authorized"}


def test_auth_sign_in_handles_2fa_then_password(monkeypatch, tmp_path, capsys):
    _base_env(monkeypatch, tmp_path)
    monkeypatch.setenv("TG_CODE", "12345")
    monkeypatch.setenv("TG_PHONE_CODE_HASH", "hash-123")
    monkeypatch.delenv("TG_PASSWORD", raising=False)

    fake = _FakeAuthClient(need_password=True)
    monkeypatch.setattr(main_mod, "_create_client", lambda *a: fake)
    asyncio.run(main_mod._run_auth_sign_in())
    assert json.loads(capsys.readouterr().out) == {"status": "password_needed"}

    monkeypatch.setenv("TG_PASSWORD", "my-2fa")
    asyncio.run(main_mod._run_auth_sign_in())
    assert json.loads(capsys.readouterr().out) == {"status": "authorized"}


def test_main_maps_invalid_code_to_friendly_error(monkeypatch, tmp_path, capsys):
    _base_env(monkeypatch, tmp_path)
    monkeypatch.setenv("TG_CODE", "00000")
    monkeypatch.setenv("TG_PHONE_CODE_HASH", "hash-123")
    monkeypatch.setattr(sys, "argv", ["tgdrive-service", "--auth-sign-in"])
    monkeypatch.setattr(main_mod, "_create_client", lambda *a: _FakeAuthClient(bad_code=True))

    with pytest.raises(SystemExit) as exc:
        main_mod.main()
    assert exc.value.code == 1
    assert "Invalid verification code" in capsys.readouterr().err
