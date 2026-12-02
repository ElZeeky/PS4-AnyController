#!/usr/bin/env bash
# app/host/build_sim.sh - build the companion for the PC (headless: screenshots/CI).
#   ./app/host/build_sim.sh            builds build/sim/companion-sim
#   ./app/host/shots.sh                runs it and writes PNGs to build/sim/shots/
# The Windows window version is built by app/host/dev.ps1.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"; cd "$ROOT"
CC="${CC:-gcc}"
OUT=build/sim; mkdir -p "$OUT"
REB=app/rebuild; HOST=sim/app/host
[ -f "$OUT/update_key.h" ] || printf '#define XCP_UPDATE_KEY_PROVISIONED 0\nstatic const unsigned char xcp_update_public_key[32] = {0};\n' > "$OUT/update_key.h"
BACKEND="${BACKEND:-$HOST/backend_headless.c}"
EXTRA="${SIM_EXTRA_LIBS:-}"
CFLAGS=(-O1 -g -std=gnu11 -Wall -Wno-unused-function -Wno-unused-variable -Wno-sign-compare -Wno-unused-parameter
  -DXCP_HOST_SIM=1 "-I$HOST/shim" "-I$HOST" -Iapp/src -Icore/include "-I$OUT" "-I$REB"
  -Ithird_party/Monocypher/src -Ithird_party/Monocypher/src/optional)
# Everything the app does with files goes through host_redirect.h.
APP="$REB/main.c $REB/editor.c $REB/install.c $REB/autorun.c $REB/transport.c $REB/update_verify.c $REB/update_http.c core/src/settings.c"
objs=()
for f in $APP; do
  o="$OUT/$(basename "${f%.c}").o"; "$CC" "${CFLAGS[@]}" -include "$HOST/host_redirect.h" -c "$f" -o "$o"; objs+=("$o")
done
for f in app/src/gfx.c app/src/sha256.c third_party/Monocypher/src/monocypher.c third_party/Monocypher/src/optional/monocypher-ed25519.c \
         $HOST/host_orbis.c $HOST/host_fs.c $HOST/sim_stubs.c $BACKEND; do
  o="$OUT/x-$(basename "${f%.c}").o"; "$CC" "${CFLAGS[@]}" -c "$f" -o "$o"; objs+=("$o")
done
"$CC" "${objs[@]}" -lm $EXTRA -o "$OUT/companion-sim"
echo "built $OUT/companion-sim"
