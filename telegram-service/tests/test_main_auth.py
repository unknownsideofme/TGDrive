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


def test_load_auth_env_validation(monkeypatch):
    monkeypatch.setenv("TG_API_ID", "not-a-number")
    monkeypatch.setenv("TG_API_HASH", "abc")
    with pytest.raises(ValueError, match="numeric"):
        main_mod._load_auth_env()

    monkeypatch.setenv("TG_API_ID", "12345")
    monkeypatch.setenv("TG_API_HASH", "  ")
    with pytest.raises(ValueError, match="TG_API_HASH"):
        main_mod._load_auth_env()


def test_harden_session_permissions(tmp_path):
    sess = tmp_path / "telegram.session"
    jrnl = tmp_path / "telegram.session-journal"
    sess.write_bytes(b"s")
    jrnl.write_bytes(b"j")
    sess.chmod(0o644)
    jrnl.chmod(0o644)
    main_mod._harden_session_permissions(str(sess))
    assert (sess.stat().st_mode & 0o777) == 0o600
    assert (jrnl.stat().st_mode & 0o777) == 0o600


def test_ensure_tg_drive_finds_existing_and_creates_when_missing(monkeypatch, tmp_path, capsys):
    _base_env(monkeypatch, tmp_path)

    class _FakeDialogClient:
        def __init__(self, dialogs):
            self._dialogs = dialogs
            self.disconnected = False

        async def iter_dialogs(self):
            for d in self._dialogs:
                yield d

        async def __call__(self, req):
            return SimpleNamespace(chats=[SimpleNamespace(id=987654321)])

        async def disconnect(self):
            self.disconnected = True

    existing = SimpleNamespace(is_channel=True, is_group=False, name="TG_DRIVE", id=-100111)
    async def _fake_start_existing(*a):
        return _FakeDialogClient([existing])
    monkeypatch.setattr(main_mod, "_start_client", _fake_start_existing)
    asyncio.run(main_mod._run_ensure_tg_drive())
    assert capsys.readouterr().out.strip() == "-100111"

    async def _fake_start_empty(*a):
        return _FakeDialogClient([])
    monkeypatch.setattr(main_mod, "_start_client", _fake_start_empty)
    asyncio.run(main_mod._run_ensure_tg_drive())
    assert capsys.readouterr().out.strip() == "-100987654321"


def test_main_usage_and_telegram_error_mappings(monkeypatch, tmp_path, capsys):
    from telethon.errors import FloodWaitError, PasswordHashInvalidError, PhoneCodeExpiredError, PhoneNumberInvalidError

    _base_env(monkeypatch, tmp_path)
    monkeypatch.setattr(sys, "argv", ["tgdrive-service", "--unknown"])
    with pytest.raises(SystemExit) as exc:
        main_mod.main()
    assert exc.value.code == 2

    cases = [
        ("--auth-request-code", PhoneNumberInvalidError(request=None), "Invalid phone number"),
        ("--auth-sign-in", PhoneCodeExpiredError(request=None), "expired"),
        ("--auth-sign-in", PasswordHashInvalidError(request=None), "2FA password"),
        ("--auth-sign-in", FloodWaitError(request=None, capture=42), "42s"),
    ]
    monkeypatch.setenv("TG_CODE", "12345")
    monkeypatch.setenv("TG_PHONE_CODE_HASH", "h")
    for flag, err, expected in cases:
        class _ErrClient(_FakeAuthClient):
            async def send_code_request(self, phone):
                raise err
            async def sign_in(self, **kw):
                raise err
        monkeypatch.setattr(sys, "argv", ["tgdrive-service", flag])
        monkeypatch.setattr(main_mod, "_create_client", lambda *a, _e=err: _ErrClient())
        with pytest.raises(SystemExit) as exc:
            main_mod.main()
        assert exc.value.code == 1
        assert expected in capsys.readouterr().err
