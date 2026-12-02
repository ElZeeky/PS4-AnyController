# Compatibility

Evidence date: **2026-10-27**. Only rows marked **confirmed** were observed driving a PS4.
PC decoder tests, class signatures and wire-format compatibility are not promoted to console
confirmation. Rows marked **tester log** come from console logs sent by other people
(`DUMPLOGS/tests from other people/`): they show what the payload did on that console, not that
the controller is fully correct.

| Result | Controller and mode | Connection | PS4 firmware | GoldHEN | Evidence / limitation |
|---|---|---|---|---|---|
| **Confirmed working** | Manba One V2, Xbox 360/XInput (`045E:028E`) | 2.4 GHz USB receiver | 11.00 | v2.4b18.10+ (exact build not logged) | 5e/5f: virtual pad created and fed; player 1 on home, menus and in games |
| **Partially working** | Manba One V2, Switch Pro (`057E:2009`, report `0x30`) | 2.4 GHz USB receiver | 11.00 | v2.4b18.10+ (exact build not logged) | 5h/5i: pad created, 400 reports, Y-axis fixed, no output errors; face-button labels still unconfirmed because the capture has no face presses |
| **Unsupported** | DualSense / DualSense Edge output features: adaptive triggers, haptics, LEDs, mic mute, battery state, touchpad coordinates | Wired USB | Any (not tested) | Not applicable | The virtual-pad API is input-only (`OPEN-13`); no path exists for game output to reach the physical pad |
| **Unsupported by design** | DualShock 4 or a DS4-mode clone | Wired USB | Any | Not applicable | Left to the console's native driver; the payload does not claim it |
| **Failing (tester logs)** | DualSense (`054C:0CE6`) basic input | Wired USB | 9.00, 10.01 and 13.52 | Not logged | Opens and claims interface 3, then every operation on its IN endpoint 0x84 fails with `SCE_USBD_ERROR_FATAL` (`0x802400FF`), a clear-halt included. A control-pipe GET_REPORT works every time (41 bytes, 17 opens on 13.52), so the device is alive and answering. Same on all three firmwares, with or without a DS4 attached; claiming the other interfaces, SET_IDLE and not detaching changed nothing. Every pad that does work reads from endpoint 1 or 2. The build now falls back to polling the input report over the control pipe; not yet tested (`OPEN-25`). The independent project AnyPad PS4 also leaves Sony pads to the console, noting that the console keeps their data endpoints |
| **Unresolved (tester logs)** | Logitech Dual Action (`046D:C216`), generic HID | Wired USB | 9.00 | v2.4b18.10 | Descriptor parsed (12 buttons) and the interface opened. A later log shows idle reads timing out normally for 50 s with no error, so the endpoint is alive, but no report has reached the payload yet (the pad may only send when a button changes, and no press is recorded). The earlier ~15 s aborts (`0x802400FF`) may have been the tester replugging it; not confirmed. Likely cause, not yet confirmed on a console: the payload asked for 64 bytes per read on an endpoint whose packets are 8 bytes, and an 8-byte report is a full packet, so the transfer waits for eight reports instead of finishing after one; the build now asks for exactly one report. Until a run with button presses exists, it is not known whether it delivers reports |
| **Partially working (tester log)** | GameSir T4 Cyclone Pro, receiver in Switch Pro mode (`057E:2009`) | 2.4 GHz USB receiver | 9.00 | v2.4b18.10 | The direct AddDevice path created and fed the pad on 9.00. Face buttons were crossed (A became Triangle, B became Circle) because the Switch Pro bit constants were wrong; fixed in code, not yet re-tested on a console |
| **Working with a bug (tester log)** | GameSir T4 Cyclone Pro, receiver in its own Xbox mode (`3537:1015`, `FF/5D/01`) | 2.4 GHz USB receiver | 9.00 | v2.4b18.10 | Opened and fed as Xbox 360, but the Manba post-Switch face workaround was applied after a Switch session. It is now limited to Microsoft vendor ids; not yet re-tested |
| **Experimental (PC tests only)** | Official Xbox 360 Wireless Gaming Receiver (`045E:0719`, interface `FF/5D/81`) | Receiver on USB, controller paired to it | Console test pending | No run | Reads the receiver's framed reports on its first compatible channel and handles explicit controller removal. Multi-controller use and third-party receivers remain unverified. Play & Charge is not a substitute for the receiver. |
| **Untested** | DualSense Edge (`054C:0DF2`) basic input | Wired USB | Not run | No run | Same profile as DualSense; Edge Fn/paddles unmapped; no hardware (`OPEN-26`) |
| **Untested** | Xbox One/Series GIP (`FF/47/D0`), including Series X pads | Wired USB | 13.52 log invalid; 11.00 not run | No run | The 13.52 log contained zero USB devices, so it proves nothing (`OPEN-24`) |
| **Untested** | 8BitDo Xbox / Switch / D-Input modes | Wired USB | Not run | No run | ID and descriptor-gate tests only; no console hardware. The log named "8bitdo Ultimate 2C doesn't work" (13.52) is byte-identical to the Nova Lite log, so it is not 8BitDo evidence |
| **Working (tester log)** | GameSir Nova Lite 2.4 GHz receiver, Xbox 360 mode (`3537:1040`) | 2.4 GHz USB receiver | 13.52 | Not logged | The direct AddDevice path created and fed the pad; sticks, D-pad and LB/RB appear in the capture. Face buttons and triggers were not pressed in that run |
| **Untested** | GameSir T4 Cyclone Pro, Xbox mode | Wired USB | Not run | No run | Expected to use standard Xbox 360 or GIP; no capture yet (`OPEN-27`) |
| **Untested** | GameSir "2" | Unknown | Not run | No run | Identity and capture are both missing (`OPEN-27`) |
| **Untested (PC evidence only)** | GameSir Nova Lite, Switch mode (`057E:2009`) | Wired USB | n/a (PC capture) | No run | 2000/2000 reports decoded by `--play`; console not run. The old decoder crossed X/B/A on this capture (367 of 2000 reports change with the corrected bit layout) |
| **Untested** | Generic HID / Logitech F310 D-Input | Wired USB | Not run | No run | Descriptor-gated parser has tests only; no descriptor or console run (`OPEN-22`) |
| **Untested** | Machenike G1, Xbox 360 mode | Wired USB | 13.52 old log | No run | Old build/log; current payload has not been run (`OPEN-24`) |

## DualSense wired USB and descriptor fixes

The regular DualSense is identified as `054C:0CE6`. The Edge is `054C:0DF2`
and still needs a separate hardware run. Sony does not list a direct wired
DualSense connection as supported on PS4. The rows above record independent
AnyController evidence.
[PlayStation DualSense FAQ](https://blog.playstation.com/2020/11/09/ps5-the-ultimate-faq/)

The 13.52 tester log recorded 136 interrupt failures with no bytes delivered
and 17 successful 41-byte feature responses. The 9.00 log also contains
interrupt failures with no bytes delivered. Neither capture contains a
confirmed input report. The 41-byte feature response establishes that the
controller responded on the control pipe. The 64-byte input report uses a
different request type and ID.
[Linux hid-playstation](https://github.com/torvalds/linux/blob/master/drivers/hid/hid-playstation.c)

The current backend requests a single 64-byte report on interrupt IN and
rejects other sizes or report IDs. If the first input is missing or invalid,
it can try one USB HID control request per open and forwards the first valid
reply immediately. Control reads remain a fallback because USB HID designates
interrupt IN for recurring input. Companion reports distinguish calibration,
accepted input on each pipe and rejected input.
[USB HID specification](https://www.usb.org/sites/default/files/hid1_11.pdf)

* **Generic HID:** composite descriptors now take controls from gamepad
  application collections without letting mouse or keyboard fields claim their
  usages. Signed logical maxima are decoded correctly.
* Test with a known USB data cable, connected directly to the PS4. Move both
  sticks, use all digital buttons, squeeze and release the triggers, and
  unplug and reconnect once. Save a support report and record whether a game
  and the console menu respond. Repeat on each firmware separately. Record
  whether a DualShock 4 was attached during the run.
* For Logitech Dual Action or another Generic HID pad, press buttons, move both
  sticks and check the hat after detection. A parsed descriptor without decoded
  reports proves enumeration only.

## Community controller follow-up

| Controller | Current state and evidence |
|---|---|
| Redragon Saturn G807 | [Redragon lists XInput and DirectInput](https://redragon.es/products/saturn-g807/). Start with XInput when the D-Input layout is crossed. The Generic HID decoder now reads four-position hats and discrete direction usages independently of X/Y. Use a matching descriptor and labeled D-pad/stick capture to establish whether that firmware and mode actually declare separate inputs. Device presets can choose independent axis sources. Console verification pending for both modes. |
| Nintendo Switch Pro + 8BitDo USB Wireless Adapter 1 | [Issue #3](https://github.com/ElZeeky/PS4-AnyController/issues/3) reports a three-button cycle on beta 1, matching the old Switch Pro bit order when the adapter sends native 0x30 frames. The corrected positional decoder has tests for all four face buttons. Alternate adapter modes should be tested separately. [8BitDo documents how to select XInput on the original adapter](https://support.8bitdo.com/Manual/USB_Adapter/switchpro_windows.html). |
| 8BitDo Ultimate 2C | The reported 13.52 log is a duplicate GameSir capture. [The dedicated Wired model manual](https://download.8bitdo.com/Manual/Controller/Ultimate/Ultimate-2C-Wired-Controller.pdf) documents forcing XInput on Windows by holding X during connection. This is a mode worth checking on PS4 for that model. Wireless models require separate evidence by transport and revision. |
| 8BitDo Ultimate 2.4G | [The manual FAQ](https://support.8bitdo.com/faq/ultimate-2-4g-controller.html) distinguishes XInput and DInput for cable and USB receiver. The earlier misplaced buttons need evidence for the selected mode; per-device remapping is available for supported reports. |
| GameSir T4 Cyclone Pro and Nova Lite | T4 Switch Pro and Xbox receiver captures on 9.00 produced input. Nova Lite receiver `3537:1040` produced input on 13.52. `3537:1041` still needs its report descriptor and independent button/axis events. [Nova Lite mode guide](https://gamesir.com/pages/faq-questions-about-nova-lite) and [T4 Cyclone Pro guide](https://gamesir.com/pages/tutorial-how-to-use-gamesir-t4-cyclone-pro). |
| EasySMX XO5 Pro, Machenike G1, Xbox Series X/S | No usable proof of the failing USB stage for all three. The EasySMX report does not identify firmware or USB mode. Machenike's two files are the same 15-byte Windows HID capture. The Series X log has zero USB devices. A console capture should record the exact model and mode and show both USB enumeration and input activity. [EasySMX manual index](https://www.easysmx.com/pages/download-driver), [Machenike G1](https://global.machenike.com/products/g1), [Microsoft USB-C model](https://www.xbox.com/es-ES/accessories/controllers/xbox-wireless-controller-usb-c). |
| Logitech Dual Action and F310 | The Dual Action driver path can open the interface on 9.00. A button or stick event has not yet been recorded from that console run. F310 D-Input remains unverified. Use the new HID source selector only once input reaches the decoder. |
| Logitech wheels, keyboard and mouse | The G29 has [native PS4 support in compatible games](https://support.logi.com/hc/en-ch/articles/360023463753-G29-Driving-Force-Racing-Wheel-Technical-Specifications). Racing wheel semantics, force feedback and translating keyboards or mice into a virtual gamepad still require separate input support. |

For Generic HID axis presets stored per VID/PID, `[hid_axes]` accepts `Left X`,
`Left Y`, `Right X`, `Right Y`, `L2` and `R2` as keys. The sources are
`Auto`, `X`, `Y`, `Z`, `Rx`, `Ry`, `Rz`, `Brake`, `Accelerator` or
`Off`. Off for a trigger disables the analog source; an assigned digital
trigger button can still set that trigger.

## Tool limitations

These are capture-tool limits, not controller support claims.

* **Linux `hidraw` and Xbox XInput/GIP.** The kernel driver owns those pads, so `/dev/hidraw`
  usually exposes no input stream. Use `/data/AnyController.log` from the console with
  `--play` instead. Empty captures are deleted and the tool explains this case.
* **Generic HID playback.** Supply the binary report descriptor from the same
  device interface and mode with `AnyController-Inspector --play capture.txt --descriptor descriptor.bin`.
  The Inspector uses the shared HID decoder with default mappings and preserves
  state between report IDs. Use one device/interface per capture. On Linux the
  matching device's binary `report_descriptor` under `/sys/class/hidraw/hidrawN/device/`
  can be copied alongside the capture. A Windows XInput capture can describe
  a different report stream from the PS4 USB one.
  [Linux HIDRAW documentation](https://docs.kernel.org/hid/hidraw.html)
* **DualSense output.** Input-only virtual pad; see `OPEN-13` in `PROGRESS.md`.

## Evidence rules

* A row becomes confirmed only after a console run on the stated firmware/GoldHEN with the
  controller in the stated mode and connection.
* PC capture playback and unit tests can prove a decoder, not a console configuration.
* Vendor IDs and packet sizes are not added from guesses; a capture or descriptor is required.
