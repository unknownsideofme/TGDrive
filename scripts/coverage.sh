#!/usr/bin/env bash
set -euo pipefail

echo "=== C++ Coverage (llvm-cov) ==="
rm -rf build-cov
cmake -S . -B build-cov \
    -DCMAKE_CXX_FLAGS="-fprofile-instr-generate -fcoverage-mapping -O0"
cmake --build build-cov -j
LLVM_PROFILE_FILE="$(pwd)/build-cov/all.profraw" ./build-cov/tgdrive_unit_tests --gtest_brief=1
xcrun llvm-profdata merge -sparse build-cov/all.profraw -o build-cov/all.profdata
xcrun llvm-cov report ./build-cov/tgdrive_unit_tests \
    -instr-profile=build-cov/all.profdata \
    -ignore-filename-regex="(tests/|/opt/homebrew/|/usr/)"

echo ""
echo "=== Python Coverage (pytest-cov) ==="
(cd telegram-service && .venv/bin/pytest --cov=telegram_service --cov-report=term-missing)
