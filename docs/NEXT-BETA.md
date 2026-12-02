# AnyController next beta

Proposed tag: `v1.2.0-beta.3`. Status: development sources. The integrated PS4 package and hardware check for this revision are pending.

## What changed since beta.2

- Native Companion with installation and restore, configuration, per-device profiles, input testing, and support report export.
- Generic HID handles four-position hats and discrete D-pad directions. The PC Inspector can replay captures with a matching binary HID descriptor.
- Wired DualSense has stricter input framing and an experimental USB recovery path. Basic input still needs confirmation on a physical PS4. DualSense Edge needs a separate hardware run.
- Support reports distinguish stale status, transport failures, rejected reports, decoded input and virtual-pad readiness.
- The official Xbox 360 USB wireless receiver has experimental support. Test each receiver and controller combination separately.

## Verification

The host suite passed 127 tests and 793 checks. Inspector replay and simulated support export passed. The previous development PKG predates the latest USB and diagnostics changes. The [compatibility matrix](COMPATIBILITY.md) records device, mode and firmware evidence.

## Before making a release

- [ ] Review the source diff and keep local logs, controller captures, toolchains, reference checkouts, private keys and generated installers out of source control. The published test fixtures are synthetic.
- [ ] Verify which payload, if any, the Companion package contains. Verify hashes and retain the source and build information that matches each binary.
- [ ] Run the [integrated PS4 11.00 checklist](PRUEBA-INTEGRADA-COMPANION.md). Record the baseline Manba result, package launch and exit, support export, and a wired DualSense run if hardware is available. Label any untested combination explicitly.
- [ ] Check the [signed-update guide](SIGNED-UPDATES.md) before advertising in-console updates. The current development package has no release public key. The public signed feed uses the latest stable release.
- [ ] Create the GitHub release for the verified revision as a **prerelease**. Attach only the newly checked assets. Keep the existing download and compatibility notes available.

For tester instructions, see [Companion diagnostics](COMPANION-DIAGNOSTICS.md).
