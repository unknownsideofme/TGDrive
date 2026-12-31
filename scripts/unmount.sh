#!/usr/bin/env bash
set -euo pipefail

MOUNT_POINT="${TGDRIVE_MOUNT_POINT:-${HOME}/TelegramDrive}"
if mount | grep -qF " on ${MOUNT_POINT} "; then
    umount "${MOUNT_POINT}" || diskutil unmount force "${MOUNT_POINT}"
    echo "Unmounted ${MOUNT_POINT}"
else
    echo "${MOUNT_POINT} is not mounted"
fi
