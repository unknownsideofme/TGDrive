"""Typed exceptions mapped to stable IPC error codes."""

from __future__ import annotations


class ServiceError(Exception):
    code: str = "INTERNAL_ERROR"

    def __init__(self, message: str, *, code: str | None = None) -> None:
        super().__init__(message)
        if code is not None:
            self.code = code
        self.message = message


class InvalidRequestError(ServiceError):
    code = "INVALID_REQUEST"


class UnsupportedVersionError(ServiceError):
    code = "UNSUPPORTED_VERSION"


class RemoteNotFoundError(ServiceError):
    code = "NOT_FOUND"


class AuthRequiredError(ServiceError):
    code = "AUTH_REQUIRED"


class RateLimitedError(ServiceError):
    code = "RATE_LIMITED"

    def __init__(self, message: str, *, retry_after_seconds: int | None = None) -> None:
        super().__init__(message)
        self.retry_after_seconds = retry_after_seconds


class NetworkFailureError(ServiceError):
    code = "NETWORK_ERROR"
