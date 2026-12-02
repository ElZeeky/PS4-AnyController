#!/usr/bin/env bash
# Runs the headless simulator through app/host/scripts/<name>.txt (default: all-screens)
# and converts every screenshot to PNG in build/sim/shots/. Needs python3 + Pillow.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"; cd "$ROOT"
NAME="${1:-all-screens}"
bash sim/app/host/build_sim.sh >/dev/null
bash sim/app/host/sandbox_reset.sh >/dev/null
mkdir -p build/sim/shots; rm -f build/sim/shots/*
XCP_HOST_ROOT=build/sim/sandbox XCP_SIM_PLAYERS="${XCP_SIM_PLAYERS:-2}" XCP_SIM_SCRIPT="sim/app/host/scripts/$NAME.txt" \
  timeout 60 ./build/sim/companion-sim >/dev/null || true
python3 - <<'PY'
import glob
from PIL import Image
for p in sorted(glob.glob('build/sim/shots/*.ppm')):
    Image.open(p).save(p[:-4] + '.png'); print(p[:-4] + '.png')
PY
rm -f build/sim/shots/*.ppm
