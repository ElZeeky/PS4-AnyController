# Companion diagnostics

Open Diagnostics to see Connection status, Payload integrity, USB events and Login slots. L1 and R1 change pages. Triangle refreshes the snapshot. Circle returns to the same section in the menu.

| Check | Evidence | Limits |
| --- | --- | --- |
| Payload status | The status file was modified within eight seconds | Requires a usable console clock |
| USB device | The latest status has a valid VID:PID for the selected source | Other devices may be visible on the bus |
| Decoded input | `connection_reports` is greater than zero for that connection | Older builds only report a cumulative count and show Unknown here |
| Virtual pad | Payload reports `pad=ready` | Verify the selected player and game input manually |
| Transport | USB events includes recognized messages and numeric endpoint and return codes | The scan reads up to the last 64 KiB of the payload log |

The tester checks the controller stream the Companion uses for navigation. It records axis ranges and buttons observed during the test. Disconnects are counted and measurements collected before the disconnect remain in the report. Starting a new test resets the measurements.

## Report format

Support writes a local `.xcpdiag` file after the user confirms the export. It starts with `XCPDIAG 1`. Each section starts with `SECTION <name> <byte-count> <sha256>`, followed by exactly that many bytes. The file ends with `END`. Use `python tools/read_support.py report.xcpdiag new-directory` to verify and extract it.

| Section | Content |
| --- | --- |
| `summary.txt` | Companion session and build, integrity result, log availability and connection snapshot |
| `companion.jsonl` | Recent Companion events from the active session |
| `payload.txt` | Allowlisted fields from one read of the saved status, with firmware, reported build, configuration revision, connection report count and age in seconds |
| `transport.txt` | Recognized USB events, endpoint error codes, byte counts and separate totals for calibration, valid interrupt/control input and rejected or undecodable input |
| `tester.txt` | Observed axis ranges, buttons and disconnect count |

Companion events use schema 1. `session` identifies the app run, `seq` is the event order, `mono_us` is process time in microseconds, `event` identifies the operation and `value` carries its numeric result. The runtime payload log is currently separate.

| Event | Numeric value |
| --- | --- |
| `pad read` | Result returned by the pad read API |
| `pad connected` | Connection flag reported to the Companion |
| `tester.controller_lost` | Read result when a previously connected tester controller disappeared |
| `shell.exit.dispatch` | Exit dispatch marker |

The Companion rotates its disk log after 1 MiB and keeps one previous file. Export includes up to 96 recent events from memory. It omits raw reports, USB strings, account names, addresses and the raw payload log. The user decides whether to share the file.

Synthetic examples for success and five failure stages are in [tests/fixtures/support](../tests/fixtures/support). The observations about mapping and assignment represent manual tester findings.

Run `python tools/read_support.py report.xcpdiag --summary` for a quick diagnosis after integrity verification. A stale snapshot cannot establish a current USB failure. A ready virtual pad cannot establish which player received it or how a game responded. The transport counters refer to messages found in the last 64 KiB of the log, so they are not lifetime or current-connection counters. The USB calibration counter is separate from input.

With a built headless simulator, run `python sim/app/host/test_support.py build/sim/companion-sim` (use the corresponding `.exe` on Windows). This runs fresh and stale sessions, verifies exported sections, checks that repeated USB errors do not erase the calibration and fallback counts, and confirms that private and corrupted data are handled as expected.

## Tester report template

- Controller model and revision, mode, and VID:PID if known
- Connection type, cable or receiver
- PS4 firmware, GoldHEN version, Companion build and payload build
- Steps to reproduce and expected behavior
- Observed behavior, error code and frequency
- Last known working build
- Attached `.xcpdiag` report

## Short hardware run for collaborators

Share the Companion and payload build identifiers with each tester. Start with one target controller and a known data cable connected straight to the console. Record whether a DualShock 4 was present. Check sticks, triggers and Cross/Circle in the menu and in one named game. Disconnect and reconnect the target once, then repeat. Export one support report after the failure or pass, before restarting the payload. If a separate controller is needed to reach Support, say so because the live tester samples the menu's input stream.

Ask for the observed stage using the following choices. Report any ambiguous result as unknown.

1. Device absent from USB.
2. Device visible, but no controls registered.
3. Controls registered, but assignment or game input failed.
4. Controls worked with a mapping or reconnect issue.
5. Menu and game worked, including after reconnect.
