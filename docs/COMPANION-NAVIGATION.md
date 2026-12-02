# Companion controller navigation

The section rail follows the OneFamily pattern of a persistent list and one action card. The selected row has a purple outline or indicator and brighter text. The Companion keeps the selected section when a screen closes. First launch selects Installation if no payload file is present.

| Screen | Navigation | Action | Return |
| --- | --- | --- | --- |
| Section rail | D-pad or left stick up and down. L1/R1 changes section | Cross opens the selected section | Options + Circle requests shell exit |
| Diagnostics | Square cycles Connection check, Integrity, USB events and Login slots | Triangle refreshes the snapshot or samples the login slot inputs | Circle |
| Controller tester | Inputs go to the tester as soon as it opens | Move sticks and press buttons to record their values | Options + Circle leaves the tester |
| Controller output | Triangle from the Controllers card opens the output test. L1/R1 selects the menu controller or a login slot | The page shows buttons held on the selected controller. Cross pulses, Square changes the light and Triangle restores it | Circle stops outputs and returns to the rail |
| Support | Review what the report contains | Cross exports a report locally | Circle |
| Input settings | Up/down selects a row. Left/right adjusts its value | Cross opens remapping or runs the selected save/load action. Square measures resting sticks or disables the auto preset when the matching row is selected | Circle. An unsaved change prompts before leaving |
| Remap buttons | Up/down selects the input. Left/right changes the destination | Square restores the selected button to Default | Circle returns to Input settings and keeps the draft |
| HID button usages | Connect a Generic HID controller before opening Input settings. Up/down selects a HID usage | Hold a physical button for two seconds and press Triangle to identify its usage. Left/right edits the destination and Cross saves the device preset | Circle returns to Input settings |
| HID axis sources | Up/down selects a stick axis or trigger destination | Left/right chooses a raw HID source. Square restores Auto. Cross saves the device preset | Circle returns to Input settings |
| Installation | Cross selects Install. Square selects Restore. Triangle selects AutoRun. L1 checks for a signed network update. R1 reviews a signed USB update | Cross confirms the displayed operation | Circle cancels the download or confirmation, or returns to the rail |

A held direction repeats after 360 ms and then every 100 ms. A button held during a controller connection is ignored as a new press. The analog stick starts navigating beyond the menu threshold. Changing a setting with the stick requires releasing vertical movement first.

The console checklist should cover every return path, simultaneous stick and D-pad input, each remap row, and disconnecting and reconnecting while a confirmation is visible. Visual legibility at TV distance and controller repeat feel still require hardware review.
