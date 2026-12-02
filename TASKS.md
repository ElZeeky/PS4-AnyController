# Development tracker

| State | Work |
| --- | --- |
| Implemented, console verification open | Companion rail, bundled install and restore, optional AutoRun, status refresh, connection settings, presets, calibration, support export and PC reader |
| Implemented, console verification open | Digital remap for 15 buttons with global and per-device persistence. Uses decoded PS4 button names. Analog triggers remain on their existing dedicated swap and threshold settings |
| Implemented, console verification open | Guided connection check backed by reports from the current USB connection. Existing payloads without that count show Unknown. Tester reports observed disconnects |
| Implemented, host | Synthetic reports for success and five failure stages, plus the diagnostics format and navigation guide |
| Implemented, host verification | Coherent support status snapshot, bounded USB evidence counters, verified report summary and automated export/privacy regression |
| Open | A single support session across app and payload, structured payload events, bounded detailed capture and evidence for player assignment |
| Implemented, console verification open | Generic HID button usage editor, held-button detection and per-device persistence. HID stick and trigger sources can also be selected per device |
| Implemented, console verification open | USB input validation for the DualSense fallback, composite HID collection filtering and signed HID axis ranges |
| Implemented, console verification open | Generic HID four-position hat and discrete D-pad decoding, descriptor-aware Inspector playback, community capture audit |
| Implemented, console verification open | Wired DualSense single-report USB reads, immediate delivery of the first good fallback sample, and transport-specific evidence in support reports |
| Implemented, console verification open | Native vibration and light test for the menu controller or any assigned login slot, with a live button sample for the selected target |
| Implemented, key and console verification open | Companion verification and transactional installation of Ed25519 signed USB payload updates. The release build requires a maintainer public key |
| Implemented, console verification open | Official Xbox 360 receiver on a single USB channel, with input framing and explicit removal handling |
| Open | Native Bluetooth support for devices rejected by the firmware, independent virtual players, in-game feedback routing and raw hat editing |
| Implemented, key and console verification open | Direct GitHub download of the signed payload, bounded redirects, HTTPS verification and independent signature verification before installing |
| Open | Profile selection by controller mode where devices share IDs, repeatable host preview and complete navigation review |
| Implemented, console verification open | Native Figma UI across twelve reference views. Host walkthrough covers diagnosis, tester reset, report export, remap, installation, restoration cancel and quit confirmation |
| Hardware required | Consolidated PS4 11.00 validation and evidence for other firmware and controller combinations |
| Prepared locally | Public README, prerelease notes, GitHub controller issue form and clean-source simulator fixture. Integrated package and PS4 validation pending |

See [the console checklist](docs/PRUEBA-INTEGRADA-COMPANION.md) for the acceptance scenarios.
