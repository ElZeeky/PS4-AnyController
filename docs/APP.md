# AnyController Companion

The current native Companion lives in `app/rebuild/`. Its main sections are
Diagnostics, Controllers, Support, Settings and Installation. Connect a
controller that the PS4 already accepts to navigate the app.

| Section | Functions |
| --- | --- |
| Diagnostics | Connection stages, payload integrity, USB events and login slots |
| Controllers | Live input sweep and native controller output test |
| Support | Review and export a local `.xcpdiag` |
| Settings | Deadzones, mappings and device presets |
| Installation | Bundled payload, restore, AutoRun and signed-update checks when enabled |

`app/rebuild/build.ps1` is the development packaging entrypoint. See the
[next beta notes](NEXT-BETA.md) for whether the current changes have been
packaged and verified, [the console checklist](PRUEBA-INTEGRADA-COMPANION.md)
for hardware testing, and [the simulator guide](../sim/app/host/LEEME.md) for PC testing.

## Historical design notes

The remaining sections describe the earlier app prototype. Its screen names,
build entrypoint and screenshots represent that prototype.

The companion is a native PlayStation 4 application: `app/`, C, its own renderer,
distributed as `release/AnyController-Companion.pkg`, installed from the XMB,
driven entirely by the DualShock 4. It manages the AnyController payload — install,
verify, roll back, configure, update — and it runs whether or not the payload is
active.

This document is the analysis and the plan the code follows.

---

## 1. Why the previous attempt was wrong, and what replaced it

The first pass built a PC-side control center: Python HTTP server, browser UI, FTP
to the console. That is not a PS4 application and it is gone. Nothing of it remains
in the product; the reusable ideas were re-implemented in C:

| PC version (removed) | Native version (now) |
|---|---|
| `companion/` Python server + `web/` UI | `app/` C application in a signed `.pkg` |
| FTP from a PC | local file I/O: the app *is* on the console |
| HTTP API + JSON envelopes | direct function calls (`model.c`) |
| Browser rendering | software rasteriser in `gfx.c` |
| HTML/CSS design system | `theme.h`, `ui.c`, baked font atlases |
| Python tests for the flow | the same checks re-expressed as C model code; C tests for settings |

Python survives only where it belongs: `tools/elf_exports.py` (build helper),
`app/tools/bake_font.py`, `app/tools/make_sfo.py`, `app/tools/make_assets.py`, and
`app/build_app.sh`'s use of `dotnet` for PKG packing. None of it is needed to *use*
the application.

---

## 2. Comparison with OneFamily

| Area | AnyController (before) | OneFamily | AnyController companion (now) |
|---|---|---|---|
| Main application | none (payload + PC CLI) | PS4 app, 11k lines C++ | PS4 app, C, ~5k lines |
| Rendering | n/a | Scene2D software framebuffer + FreeType + PNG assets | software framebuffer, baked glyph atlases, vector icons — no asset loader, no system font module |
| UI model | n/a | immediate mode, per-screen switch on a tab id | immediate mode, geometric focus model, focus tracked by id |
| Input | n/a | `scePadReadState` edge checks | `scePadReadState` → edge + held state machine with repeat |
| Configuration | compile-time `xcp_config` | INI + per-controller profiles | one INI, shared C parser with the payload, verified by revision |
| App ↔ payload | log only | INI + IPC marker files | INI + status heartbeat + FNV-1a revision echo |
| Payload install | manual FTP | copies bundled payload, writes AutoRun | copies bundled payload, read-back + SHA-256, `.bak`, AutoRun with backup |
| Updates | none | GitHub API, downloads `.pkg` | GitHub API, downloads ELF, verifies before replacing |
| Packaging | none | `clang++` + `create-fself` + PkgTool | `zig cc` + `ld.lld` + `create-fself` + PkgTool (validated) |

**Deliberately not copied:** kernel/Bluetooth patching, rumble, gyro, adaptive
triggers, multi-slot virtual pads, the PS4-side `.pkg` self-installer, per-controller
profile files, PNG icon packs, and FreeType. Each is either outside this payload's
capability (it creates an input-only pad) or would add a system module and an asset
pipeline for no user-visible gain.

**Adopted:** the companion-app shape itself, a bundled payload with AutoRun
management, INI as the single configuration source, GitHub Releases as the update
feed, and the discipline of showing the user real state instead of instructions.

---

## 3. Structure

```
app/
  src/
    main.c        shell: frame loop, section routing, modal, toast
    app.h         shared state between shell and screens
    gfx.[ch]      software renderer: spans, rounded rects, arcs, text
    font_data.h   generated glyph atlases (Inter, OFL)
    brand_logo.h  generated RGBA mark from the root logotipo.png
    trig.h        generated cosine table (no libm on the console path)
    ui.[ch]       chrome, widgets, icons, geometric focus model
    theme.h       palette, type scale, spacing, layout constants
    model.[ch]    everything the app knows and every write it performs
    plat_ps4.c    video out, ScePad, libc file I/O, SceHttp/Ssl
    plat_host.c   the same interface for PC preview renders
    platform.h    the single seam between the app and the machine
    version.h     app version, title id, release feed
  screens/        home, controllers, settings, payload, updates, diagnostics, about
  tools/          bake_font.py, make_sfo.py, make_assets.py, preview.c
  sce_sys/        param.sfo, icon0.png, pic0.png (generated)
  sce_module/     libc.prx, libSceFios2.prx (OpenOrbis runtime modules)
  pkg.gp4         package project
  build_app.sh    ELF → eboot.bin → .pkg
```

Screens contain no business logic: they draw, register focusables, and call
`model.c`. `model.c` contains no drawing. `plat_*.c` contains no policy.

---

## 4. The screens

**Home** — four status cards (payload, runtime, configuration, controller), one
attention strip with the single most important warning, four quick actions, and
System/Files panels. Overall state is a badge: Ready, Needs attention, Installed
not running, Not installed.

**Controllers** — a live input tester fed by the console's own pad read (sticks,
d-pad, face buttons, shoulders, options), next to what the *payload* reports about
the controller it captured. The two can legitimately differ and the screen says so.

**Settings** — three columns (General, Input, Axes and layout) bound to
`xcp_settings`, with dirty tracking, per-field validation ranges that mirror the C
parser, Save / Discard / Reset, and a revision badge that only says "in effect"
when the payload reports the same FNV-1a revision as the bytes on disk.

**Payload** — installed file, version (runtime first, manifest second), integrity,
SHA-256, rollback point, runtime evidence, AutoRun toggle, and the four actions
the app can actually perform.

**Updates** — two cards, never merged: the payload (installed vs latest, notes,
download-and-install) and the companion (this build, and the honest statement that
a companion update goes through the Package Installer). No check runs at startup.

**Diagnostics** — the payload log tail, every field of the status file without
interpretation, and the environment.

**About** — what this is, what it is built on, and the terms.

---

## 5. Design system

Near-black plum surfaces, hairlines instead of shadows (the software rasteriser has
no cheap blur), and the violet-to-magenta palette from logotipo.png. Green, amber
and red remain reserved for status.

- Surfaces range from #08070C to #282134; dividers use muted plum-gray tones.
- Brand accent #8E35C8, highlight #C02DC8; selected rows use a dark violet tint.
- Inter is baked at 12/15/18/18/23/31/54 px with named roles (F_MICRO to F_HERO);
  micro labels are uppercase with 1px tracking.
- Spacing uses 4 to 72 px; radii are 8/12/16/22 px; canvas is fixed at 1920x1080.
- Focus: a 2px accent ring plus a 3px inset glow on the focused rectangle; the row
  tint stays visible at TV distance.
- States: focused, selected rail item, disabled with a reason, field error, empty
  panel, toast and confirmation modal.
- Only two transitions exist, both cheap: toast slide-in and the rail highlight.

The user-supplied logo is shown in the sidebar and About screen. make_assets.py
crops its transparent margins, generates brand_logo.h for the software renderer,
and creates the XMB icon0.png and pic0.png. The UI icon set is drawn from
primitives: home, pad, gear, cube, download, refresh, pulse, info, check, warning,
cross, play and save.
---

## 6. The configuration system

`/data/AnyController.ini`, schema 1, parsed by `core/src/settings.c` — the *same*
file compiled into the payload, so there is exactly one grammar and one validator.

- Defaults are written by the payload on first run; the app writes them on save.
- Validation ranges are the parser's: capture 0–2000, deadzone 0–127, trigger
  0–255, idle 4–100 ms.
- `auto` on the two Y-inversion keys means "whatever this family needs", because a
  boolean in a shared file would break either Xbox or DualSense silently.
- Saving: serialise → write → **read back and compare bytes** → compare the FNV-1a
  revision with the one the payload reports. "Applied" is a fact, not an assumption.

---

## 7. Payload management

Install (bundled copy → `/data/payloads/AnyController.elf`):
1. Load `/app0/assets/payload/AnyController.elf`, refuse anything that is not a
   64-bit ELF.
2. Keep the current payload as `AnyController.elf.bak`.
3. Write `AnyController.elf.new`, read it back, compare bytes.
4. Rename over the target, read back again, compare **SHA-256**.
5. On any mismatch: restore the backup and report the failure.
6. Record version/size/hash/time in `/data/AnyController.installed`.

AutoRun edits `/data/GoldHEN/payloads.ini`: only the AnyController line, other
payloads untouched, `.bak` written first, file read back to confirm.

Update: `api.github.com/repos/ElZeeky/PS4-AnyController/releases/latest`, semver
comparison including prereleases, the first `.elf` asset, download to a temp file,
ELF check, then the same swap-and-verify path.

The payload itself is started by GoldHEN (AutoRun or LaunchPad); the app never
launches it behind the user's back.

---

## 8. Building

```bash
./app/build_app.sh            # ELF, eboot.bin, param.sfo, assets, .pkg, validation
./app/build_app.sh --check    # compile only
```

Needs zig, the OpenOrbis toolchain (headers, `crt1.o`, `link.x`, stub libraries,
`create-fself`, `PkgTool`), and `dotnet` for packing. Two details worth knowing:

- the link uses `zig ld.lld` directly, because `zig cc` insists on its own C
  runtime start file for an OS target, which collides with OpenOrbis `crt1.o`;
- libraries are passed as file paths, because the toolchain path contains a colon
  on Windows and lld reads `-l` values after it as library modifiers.

Output: `release/AnyController-Companion.pkg` (validated by `pkg_validate`).

Preview without a console:

```bash
zig cc -DXCP_HOST_PREVIEW -Iapp/src -Icore/include \
  app/tools/preview.c app/src/*.c core/src/settings.c app/screens/*.c -o build/preview
XCP_HOST_ROOT=app/tests/fixture build/preview   # writes build/preview-*.ppm
```

`app/tests/fixture` holds a plausible console: ini, status, manifest, log, and a
payload file. `docs/screenshots/app-*.png` are rendered from it.

---

## 9. Verification

| Check | Result |
|---|---|
| `./build.sh test` (payload + core + settings) | 118 tests / 711 checks, 0 failed |
| `./app/build_app.sh --check` | 12 objects compile for `x86_64` PS4 target, no warnings |
| `./app/build_app.sh` | links (685 KiB ELF) → `eboot.bin` (370 KiB) → **6.6 MB `.pkg`, `pkg_validate` all OK** |
| `param.sfo` | written and accepted by PkgTool (title `XCPP00001`) |
| All seven screens | rendered from the fixture in `docs/screenshots/` |
| Real console | **not tested.** No console is available here. |

Not verified, therefore not claimed: that the package installs and launches on
hardware, that `sceVideoOut`/`scePad` calls behave as expected under GoldHEN, that
GitHub's TLS handshake succeeds with the accept-any-certificate callback, and that
the payload's heartbeat is visible to the app on a real filesystem. Those are the
first four things to check on a console.
