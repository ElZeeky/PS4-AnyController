# Known issues and verification gaps

| Issue | Evidence and next verification |
| --- | --- |
| Options + Circle crash | Previous logs end after the app exit message. Companion now requests a shell return and records the dispatch. Actual return still requires PS4 verification |
| Figma UI hardware verification | The native renderer was exercised and inspected at 1280 × 720 on PC. PS4 11.00 validation remains open for safe-area readability, controller repeat and hold timing, and both exit paths |
| Player assignment | Virtual pad readiness establishes pad creation. It does not establish that a specific player or game accepts it |
| Tester active source | Tester samples the Companion navigation pad. It cannot identify the physical source behind a merged input stream |
| Device identity | Matching VID/PID pairs share a preset. Mode-specific identity and same-model instances need separate evidence |
| Direct updates | USB and GitHub updates verify against a build-time Ed25519 key. Online update activation needs the release public key, a published signed asset, and a hardware check that the console trust store accepts GitHub's certificate chain |
| Bluetooth | OneFamily's unsupported-device pairing depends on console firmware allowlist changes. Companion has no independent Bluetooth transport. Native controllers already accepted by PS4 and receivers that expose USB data use their existing paths |
| Virtual multiplayer | Login slots can sample input exposed by PS4. The USB payload still owns one source and one virtual pad. No game player order is inferred from the login list |
| Output routing | Companion can target the menu controller or a controller exposed in a login slot through public pad calls. The payload does not forward in-game feedback to captured controllers |
| Compatibility scope | PS4 11.00 is the initial hardware target. Evidence for other versions and controllers belongs in the compatibility matrix |
| Wired DualSense input | Older 9.00 and 13.52 captures show zero bytes on failed interrupt reads. The 13.52 capture confirms calibration only. The updated interrupt and control paths still need a genuine 64-byte input frame and working menu and game input on physical hardware |
