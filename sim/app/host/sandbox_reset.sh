#!/usr/bin/env bash
# Recreates app/host/sandbox (the fake console disk) from the test fixture.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"; cd "$ROOT"
rm -rf build/sim/sandbox; mkdir -p build/sim/sandbox
cp -r app/tests/fixture/data build/sim/sandbox/data
mkdir -p build/sim/sandbox/app0/assets/payload build/sim/sandbox/data/payloads
python3 -m base64 -d app/tests/fixture/app0/assets/payload/AnyController.fixture > build/sim/sandbox/app0/assets/payload/AnyController.elf
cp build/sim/sandbox/app0/assets/payload/AnyController.elf build/sim/sandbox/data/payloads/AnyController.elf
touch build/sim/sandbox/data/AnyController.status   # the app calls a status "recent" by file time
echo "sandbox ready: build/sim/sandbox"
