#!/usr/bin/env bash
set -euo pipefail

cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure

(cd telegram-service && .venv/bin/pytest -q)
(cd macos-app && swift build --product TelegramDriveApp)
echo "PASS: all C++, Python, and Swift builds/tests succeeded"
