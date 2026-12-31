#!/usr/bin/env bash
set -euo pipefail

STATE_DIR="${TGDRIVE_STATE_DIR:-${HOME}/.telegram_drive}"
MOUNT_POINT="${TGDRIVE_MOUNT_POINT:-${HOME}/TelegramDrive}"
MAX_CACHE_BYTES="${TGDRIVE_MAX_CACHE_BYTES:-536870912}"
BIN="${TGDRIVE_BIN:-build/telegram_drive}"

mkdir -p -m 700 "${STATE_DIR}"
mkdir -p "${MOUNT_POINT}"

exec "${BIN}" \
    --db "${STATE_DIR}/metadata.db" \
    --staging "${STATE_DIR}/staging" \
    --socket "${STATE_DIR}/telegram_service.sock" \
    --max-cache-bytes "${MAX_CACHE_BYTES}" \
    -f -o backend=fskit,local,volname=TelegramDrive \
    "${MOUNT_POINT}"
