# PS4-AnyController

[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![Payload binary: GPL-3.0](https://img.shields.io/badge/payload_binary-GPL--3.0-orange.svg)](NOTICE)
[![Controller and firmware evidence](https://img.shields.io/badge/compatibility-evidence-informational.svg)](docs/COMPATIBILITY.md)


[![Platform: PS4 · GoldHEN](https://img.shields.io/badge/platform-PS4_%7C_GoldHEN-003791.svg)](#requirements)
[![Discord](https://img.shields.io/badge/Discord-join-5865F2.svg)](https://discord.gg/4TtyCpdgFq)

PS4-AnyController lets supported third-party USB controllers provide input on a PS4 running GoldHEN. Support depends on the controller, USB mode and console firmware. See the [compatibility matrix](docs/COMPATIBILITY.md) for the evidence behind each result.

This branch includes the development version of [AnyController Companion](docs/APP.md), compatibility fixes and improved diagnostics. The [Releases page](https://github.com/ElZeeky/PS4-AnyController/releases) shows the builds available for download. See the [next beta notes](docs/NEXT-BETA.md) for the status of those changes.


> Based on [crucifix86/xbox_controller_plugin](https://github.com/crucifix86/xbox_controller_plugin)
> (MIT). That project gives the pad player **2**; this is about player **1**. See [NOTICE](NOTICE).

---

## Features

- USB input through a virtual DualShock 4 for supported configurations.
- Built-in Xbox, Switch and DualSense report decoders, plus descriptor-based Generic HID decoding.
- Configurable deadzones, trigger thresholds and button mapping. Companion also manages per-device presets.
- A native Companion with installation, restore, input testing, optional AutoRun and local support reports.
- A PC Inspector for capturing or replaying input, including Generic HID replay with its binary report descriptor.

## Requirements

- A PS4 running GoldHEN. The primary validation target is **PS4 11.00**. Logs from 9.00 and 13.52 cover specific controllers and builds.
- A USB data cable or receiver that exposes the controller to the console.
- A controller already accepted by the PS4 for setup and testing.

## Compatibility

**Confirmed historical combination:** Manba One V2, Xbox 360/XInput mode over its 2.4 GHz USB receiver, PS4 11.00. Tester logs also show input from specific GameSir T4 and Nova Lite combinations. The [compatibility matrix](docs/COMPATIBILITY.md) lists the evidence, firmware, mode and limitations for each device.

Wired DualSense input remains experimental. The official Xbox 360 USB wireless receiver also needs physical testing. DS4-mode devices use the console's native driver. Game output to captured controllers, unsupported Bluetooth pairing, keyboard/mouse translation and wheel-specific input are outside current verified support.

## Install

Use a package or executable from the [Releases page](https://github.com/ElZeeky/PS4-AnyController/releases) and follow that release's installation notes. The [payload guide](docs/DEPLOY-PS4-PAYLOAD.md) covers the standalone payload. The [Companion guide](docs/APP.md) describes the native app and development status.

On builds that offer the L3+R3 touchpad shortcut, it is opt-in. Leave it disabled when the game uses simultaneous stick clicks for gameplay.

## Report a compatibility issue

Use the [GitHub issue form](https://github.com/ElZeeky/PS4-AnyController/issues/new/choose). Include firmware, GoldHEN and build versions, controller model and mode, cable or receiver, and whether it works in a game after reconnecting. If Companion is available, attach a reviewed `.xcpdiag` from **Support**. See the [diagnostic guide](docs/COMPANION-DIAGNOSTICS.md).


### DualSense and DualSense Edge

The wired standard DualSense (`054C:0CE6`) and DualSense Edge (`054C:0DF2`) use USB
input report `0x01` (64 bytes). Basic input is **implemented and PC-tested, but not yet
confirmed on a console**: both sticks, both analog triggers, face buttons, shoulders,
D-pad, L3/R3, PS, Create/Options and the touchpad click. Edge pads use the same basic
profile; the Edge's Fn and paddle bits are left unmapped unless you remap them to
standard buttons in the controller's own profile. The physical touchpad click passes
through as a held button.

Not supported: adaptive-trigger effects, haptics, lightbar/player LEDs, mic mute,
battery state and touchpad coordinates. The virtual pad API used here is input-only
(`OPEN-13`), so there is no path for game output to reach the physical controller.
Wired basic input still needs an end-to-end console test. See the [DualSense evidence](docs/COMPATIBILITY.md#dualsense-wired-usb-and-descriptor-fixes).

### Third-party controllers

The payload uses existing wire formats rather than guessed ids: Xbox 360
(`FF/5D/01`), Xbox One/Series GIP (`FF/47/D0`), Switch Pro (`057E:2009`) and
descriptor-gated Generic HID for D-Input pads. 8BitDo pads are expected to work through
their Xbox, Switch or D-Input modes, but that is a class/id expectation, not a console
confirmation. A GameSir T4 Cyclone Pro in Xbox mode should use Xbox 360 or GIP if it
exposes the standard interface; the exact "GameSir 2" model still needs to be
identified. If a pad exposes a vendor-specific HID report instead, send an
`AnyController-Inspector --capture` dump before a profile is added.

---

## How it works

The payload reads USB input reports, decodes their controller format and feeds normalized input to a virtual DualShock 4. Companion manages settings and support reports. The PC Inspector exercises the same decoders.

See [PROGRESS.md](PROGRESS.md) for the engineering history and [ISSUES.md](ISSUES.md) for outstanding verification.


## Building

Everything goes through `build.sh`. It finds a portable Zig automatically and falls back to
`clang`/`ld.lld` if present.

```bash
scripts/fetch_vendor.sh      # clone the reference repos at pinned revisions
./build.sh test              # run the 118 unit tests
./build.sh cli               # build the PC inspector for this machine (host/)
./build.sh cli-linux         # cross-compile the static Linux inspector
./build.sh payload           # cross-compile the payload -> build/ps4/AnyController.elf
./build.sh package           # assemble release/ (payload + both inspectors)
```

`./build.sh payload` needs **Zig**, **Python** and the **OpenOrbis** toolchain
(`.tools/oo/OpenOrbis/PS4Toolchain`, release v0.5.4). It clones the public `ps4-payload-sdk`
for its CRT *sources* on first use — that CRT is GPL-3.0, so the payload binary is GPL-3.0
even though the sources here are MIT (see [NOTICE](NOTICE)).

`scripts/fetch_vendor.sh` clones the reference sources; the two toolchains are not scripted,
so download them yourself:

- [OpenOrbis v0.5.4 `toolchain-llvm-18.tar.gz`](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/releases/download/v0.5.4/toolchain-llvm-18.tar.gz)
  — extract to `.tools/oo/OpenOrbis/PS4Toolchain`
- [Zig 0.17.0 win64](https://ziglang.org/download/0.17.0/zig-x86_64-windows-0.17.0.zip)
  — extract to `.tools/zig`

---

## PC inspector

`AnyController-Inspector` captures a controller and decodes everything without a console. No
hidapi, no libusb, no Zadig, no driver swap — Windows uses SetupAPI, Linux uses
`/dev/hidraw` directly.

Double-click it (or run it with no arguments) and it scans for a controller, captures 30 seconds
of raw reports, writes `AnyController-capture-XXXX-YYYY.txt` next to the executable, then
decodes it automatically and prints the buttons and stick ranges it saw. Press every button and
move both sticks while it runs. That file is what to send when reporting a new pad.

```bash
./build/AnyController-Inspector                # capture + analyze automatically
./build/AnyController-Inspector --capture 45   # capture only, explicit duration
./build/AnyController-Inspector --list         # what is plugged in and what we make of it
./build/AnyController-Inspector --selftest     # synthetic reports through the whole pipeline
./build/AnyController-Inspector --mock         # the player-1 policy decisions, no hardware
./build/AnyController-Inspector --play FILE    # decode a capture or a payload log
./build/AnyController-Inspector --play FILE --descriptor FILE.bin
./build/AnyController-Inspector --live 20      # Windows only: read the real pad, print coverage
```

On Linux, use `build/AnyController-Inspector-linux-x86_64`, or the packaged
`setup-linux.sh` / `run-linux.sh` pair. `setup-linux.sh` installs one udev rule so
`/dev/hidraw*` is readable without sudo; `run-linux.sh` starts the tool from its own folder.
Xbox 360/One/Series in XInput/GIP mode usually do not expose `/dev/hidraw`, so use the payload
log `/data/AnyController.log` with `--play` for those. A Switch Pro / `057E:2009` capture is
decoded from its full 64-byte `0x30` report; `samples/switch-pro-reports.txt` is a known-good
playback fixture. For Generic HID/D-Input, use `--descriptor` with the matching
binary report descriptor to rebuild the field map. If a capture contains no input reports, it is removed and
the tool reports whether the interface was readable but silent (including the XInput/GIP and
Linux `hidraw` cases).

`--live` is a real cross-check: Windows exposes the pad's semantic state through XInput,
whose button mask is byte-identical to the Xbox 360 wire mask, so the tool packs it into a
real report and runs it through the same decoder the console runs. See
`samples/xbox360-reports.txt` for a worked example of the byte layout, and
`samples/dualsense-reports.txt`, `samples/xbox-series-reports.txt` and
`samples/switch-pro-reports.txt` for the newer profiles.
Capture files carry their VID/PID in the header, so `--play` picks the right protocol
even when two pads share the same report id or length.

Captures contain only controller state, but may include a `# path:` line with a local device
path. Delete it before sharing. Send firmware logs and `.bin` dumps privately, never in a public
issue; see [`packaging/DUMPER.txt`](packaging/DUMPER.txt).

---

## Layout

| Path | Contents |
|---|---|
| `core/` | pure C, no PS4 headers: HID report → platform-neutral pad state |
| `usb/` | open/read/close: `usb_sceusbd` (PS4), `usb_mock` (tests), `usb_common` |
| `router/` | the player-1 decision (`router.c`), every platform call injected |
| `mocks/` | a fake scePad/sceUserService, plus report-packing helpers |
| `host/` | the PC-side tool (`pc_tool.c`, `hid_capture.c`, shipped as `AnyController-Inspector`) |
| `ps4/` | the payload (`payload/`), Orbis glue (`src/`), `build_payload.sh`, the libScePad patch, plus the `hello/` and `dumper/` diagnostic payloads |
| `packaging/` | `INSTALL.txt`, `DUMPER.txt`, `INSPECTOR.txt`, and the Linux inspector helpers used to assemble `release/` |
| `tests/` | 98 tests, 592 checks, no test-framework dependency |
| `samples/` | hex report dumps for `--play` |
| `app/` | the native PS4 companion application: C, own renderer, packaged as `.pkg` |
| `docs/` | deployment guides and `docs/logs/` (real console run logs) |

---

## Safety

- The payload only ever reports what the controller sends; it never presses anything by
  itself.
- If `sceUsbd` or the virtual-device API is unavailable, it says so and stops; it never
  touches your existing controllers.
- With the controller absent, no virtual device is created at all — the console is untouched.
- Nothing is written outside `/data/`, and nothing is permanent — the libScePad patch lives
  only in the payload process's RAM.

Deploying is deliberately a manual step; nothing here touches your console on its own.

---

## Community

Want to help the project — testing on other firmware or controllers, bug reports, or code?
Join the [Discord](https://discord.gg/4TtyCpdgFq).

---

## Credits & licence

The HID → OrbisPadData mapping derives from
[crucifix86/xbox_controller_plugin](https://github.com/crucifix86/xbox_controller_plugin)
(MIT). Full credits and third-party licences: [NOTICE](NOTICE).

The sources in this repository are **MIT** ([LICENSE](LICENSE)). The compiled payload binary
contains the GPL-3.0 `ps4-payload-sdk` CRT and is therefore **GPL-3.0**.
