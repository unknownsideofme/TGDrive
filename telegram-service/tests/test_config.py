import pytest

from telegram_service.config import ServiceConfig


def test_from_env_rejects_oversized_socket_path(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setenv("TG_API_ID", "12345")
    monkeypatch.setenv("TG_API_HASH", "dummy-hash")
    monkeypatch.setenv("TG_STORAGE_CHANNEL", "-100123")
    monkeypatch.setenv("TG_SOCKET_PATH", "/tmp/" + "a" * 100 + ".sock")

    with pytest.raises(ValueError, match="104-byte"):
        ServiceConfig.from_env()


def test_from_env_accepts_short_socket_path(monkeypatch: pytest.MonkeyPatch) -> None:
    monkeypatch.setenv("TG_API_ID", "12345")
    monkeypatch.setenv("TG_API_HASH", "dummy-hash")
    monkeypatch.setenv("TG_STORAGE_CHANNEL", "-100123")
    monkeypatch.setenv("TG_SOCKET_PATH", "/tmp/tgd.sock")

    cfg = ServiceConfig.from_env()
    assert cfg.api_id == 12345
    assert cfg.socket_path == "/tmp/tgd.sock"
