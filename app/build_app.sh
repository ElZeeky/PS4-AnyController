#!/usr/bin/env bash
#
# app/build_app.sh - build the native PS4 companion: ELF -> eboot.bin -> .pkg
#
# Needs three things, all already used by this project:
#   zig          (compiler, both the freestanding target and the linker)
#   OpenOrbis    (headers, crt1.o, link.x, SCE stub libraries, create-fself, PkgTool)
#   dotnet       (PkgTool.Core is a .NET assembly; used only to pack and validate)
#
#   ./app/build_app.sh            full build, ends with a validated .pkg
#   ./app/build_app.sh --check    compile only, no link (fast syntax pass)
#
# Environment overrides: OO_PS4_TOOLCHAIN, ZIG, ZIG_DOTNET
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

OO="${OO_PS4_TOOLCHAIN:-$ROOT/.tools/oo/OpenOrbis/PS4Toolchain}"
OUT="$ROOT/build/app"
OBJ="$OUT/obj"

ZIG="${ZIG:-}"
if [ -z "$ZIG" ]; then
  for cand in "$ROOT/.tools/zig/zig.exe" "$ROOT/.tools/zig/zig" "$(command -v zig || true)"; do
    [ -n "$cand" ] && [ -x "$cand" ] && ZIG="$cand" && break
  done
fi
[ -n "$ZIG" ] || { echo "no zig found; set ZIG" >&2; exit 1; }
[ -d "$OO/include/orbis" ] || { echo "OpenOrbis not found at $OO" >&2; exit 1; }

PY="${PYTHON:-py}"
"$PY" -c "import sys" 2>/dev/null || PY=python3

say() { printf '\033[1m== %s\033[0m\n' "$*"; }
die() { printf '\033[31m%s\033[0m\n' "$*" >&2; exit 1; }

TITLE_ID="XCPP00001"
CONTENT_ID="UP9000-XCPP00001_00-ANYCONTROLLER000"

mkdir -p "$OBJ" "$OUT"

# ui.c includes the generated, downsampled logo; refresh it before compiling.
say "generating the branded logo and XMB art"
"$PY" "$ROOT/app/tools/make_assets.py" || die "asset generation failed"

CFLAGS=(
  --target=x86_64-freestanding
  -nostdinc
  -isystem "$OO/include"
  -isystem "$OO/include/orbis/_types"
  -fshort-wchar -fPIC -funwind-tables -fno-stack-protector
  -O2 -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare
  -DORBIS=1 -D__ORBIS__=1 -DPS4=1 -DOO=1 -DPS4_APP=1
  -D__BSD_VISIBLE=1 -D_BSD_SOURCE=1
  -I"$ROOT/app/src" -I"$ROOT/core/include"
  -std=gnu11
)

SOURCES=(
  "$ROOT"/app/src/*.c
  "$ROOT"/app/screens/*.c
  "$ROOT/core/src/settings.c"
)

# The host preview implementation must never end up in eboot.bin.
SRCS=()
for f in "${SOURCES[@]}"; do
  case "$(basename "$f")" in
    plat_host.c) continue ;;
  esac
  SRCS+=("$f")
done

say "compiling $((${#SRCS[@]} - 1)) objects with $(basename "$ZIG")"
OBJS=()
for f in "${SRCS[@]}"; do
  # Unique object names: app/screens/settings.c and core/src/settings.c are both
  # "settings.c" and would collide.
  case "$f" in
    */app/src/*) prefix="app-" ;;
    */app/screens/*) prefix="screen-" ;;
    *) prefix="core-" ;;
  esac
  o="$OBJ/${prefix}$(basename "${f%.c}").o"
  printf '  CC %s\n' "$(basename "$f")"
  "$ZIG" cc "${CFLAGS[@]}" -c "$f" -o "$o" || die "compile failed: $f"
  OBJS+=("$o")
done

if [ "${1:-}" = "--check" ]; then
  say "app sources compile clean (no link)"
  exit 0
fi

# --- fonts and metadata -----------------------------------------------------
if [ ! -f "$ROOT/app/src/font_data.h" ]; then
  say "baking the font atlases"
  "$PY" "$ROOT/app/tools/bake_font.py" || die "font bake failed"
fi

say "generating param.sfo"
"$PY" "$ROOT/app/tools/make_sfo.py" || die "sfo generation failed"

# --- bundled payload --------------------------------------------------------
if [ "${SKIP_PAYLOAD:-0}" != "1" ]; then
  if [ ! -f "$ROOT/build/ps4/AnyController.elf" ]; then
    say "building the payload to bundle"
    ./build.sh payload || die "payload build failed (set SKIP_PAYLOAD=1 to pack an empty slot)"
  fi
  mkdir -p "$ROOT/app/assets/payload"
  cp "$ROOT/build/ps4/AnyController.elf" "$ROOT/app/assets/payload/AnyController.elf"
  echo "  bundled $(stat -c%s "$ROOT/app/assets/payload/AnyController.elf" 2>/dev/null || wc -c <"$ROOT/app/assets/payload/AnyController.elf") bytes of payload"
fi

# --- link -------------------------------------------------------------------
say "linking the ELF"
ELF="$OUT/companion.elf"
# Libraries are named by file, not with -l: on a Windows host the toolchain path
# contains a colon, which lld reads as a library modifier.
LIBS=(
  "$OO/lib/libc.a"
  "$OO/lib/libkernel.so"
  "$OO/lib/libSceVideoOut.so"
  "$OO/lib/libSceSysmodule.so"
  "$OO/lib/libScePad.so"
  "$OO/lib/libSceUserService.so"
  "$OO/lib/libSceNet.so"
  "$OO/lib/libSceNetCtl.so"
  "$OO/lib/libSceSsl.so"
  "$OO/lib/libSceHttp.so"
)
for l in "${LIBS[@]}"; do [ -f "$l" ] || die "missing library: $l"; done

# lld is invoked directly rather than through `zig cc`: the driver insists on
# adding its own C runtime start file for an OS target, which collides with the
# OpenOrbis crt1.o this ELF has to use.
"$ZIG" ld.lld -m elf_x86_64 -pie --script="$OO/link.x" --eh-frame-hdr \
  "$OO/lib/crt1.o" \
  "${OBJS[@]}" \
  "${LIBS[@]}" \
  -o "$ELF" || die "link failed"

# --- eboot + pkg ------------------------------------------------------------
say "creating eboot.bin"
# create-fself locates its own data files through this variable.
export OO_PS4_TOOLCHAIN="$OO"
FSELF="$OO/bin/windows/create-fself.exe"
[ -x "$FSELF" ] || FSELF="$OO/bin/linux/create-fself"
[ -x "$FSELF" ] || FSELF="$OO/bin/macos/create-fself"
"$FSELF" -in "$ELF" -out "$OUT/companion.oelf" \
  -eboot "$ROOT/app/eboot.bin" -paid 0x3800000000000011 || die "create-fself failed"

mkdir -p "$ROOT/app/sce_module"
for m in libc.prx libSceFios2.prx; do
  if [ ! -f "$ROOT/app/sce_module/$m" ]; then
    cp "$OO/samples/hello_world/sce_module/$m" "$ROOT/app/sce_module/$m"
  fi
done

if ! command -v dotnet >/dev/null 2>&1; then
  say "eboot.bin built; dotnet is missing so the .pkg step was skipped"
  exit 0
fi

say "packing $CONTENT_ID.pkg"
( cd "$ROOT/app" && dotnet --roll-forward LatestMajor "$OO/bin/windows/PkgTool.Core.dll" \
    pkg_build pkg.gp4 . ) || die "pkg_build failed"

say "validating the package"
( cd "$ROOT/app" && dotnet --roll-forward LatestMajor "$OO/bin/windows/PkgTool.Core.dll" \
    pkg_validate "$CONTENT_ID.pkg" ) || die "pkg_validate failed"

mkdir -p "$ROOT/release"
cp "$ROOT/app/$CONTENT_ID.pkg" "$ROOT/release/AnyController-Companion.pkg"
say "built release/AnyController-Companion.pkg"
