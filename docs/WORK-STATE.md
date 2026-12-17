# Work state

## 2026-12-17, evening: multiplayer and server list

Design and results: MULTIPLAYER.md, NET-T1 to NET-T7 in TEST-MATRIX.md. The owner authorized answering the three dead online checks locally and publishing the source; deploying a public server still needs approval.

Files: `src/lan_*`, `src/server_list*` (the page), `src/server_directory.*` and `src/list_server.cpp` (internet list), `tests/lan_test.cpp`.

Two copies on one PC: `DRIVERSF_PLAY_SESSION=A` and `B` with `scripts/play.py start --env ...`; give each its own `DRIVERSF_LAN_ADDRESS` (127.0.0.2, 127.0.0.3) and `DRIVERSF_LAN_DATA`. Press a button about every 20 seconds or the title removes the player.

Next: SERVER-01 (a match without a player on that PC), then NET-01e with people. The launcher was open during this work: the new one is in `out/launcher-check`.

## 2026-12-17, PC SETTINGS in the original Options page

Done on Xbox 360: see NATIVE-SETTINGS.md for the design and ABI, and PCS-01 to PCS-15 in TEST-MATRIX.md for results.

New files: `src/native_options.*`, `src/pc_settings.*`, `src/test_control.*`, `src/native_menu_trace.cpp`, `tests/pc_settings_test.cpp`, `scripts/play.py`, `scripts/guestmem.py`. Changed: `src/DriverSFRecomp_hooks.cpp`, `CMakeLists.txt`, `launcher/Program.cs`, `scripts/recomp.ps1` (`-MenuTrace`, `-Action Test`), `scripts/package-source.ps1`, `scripts/validate-source.ps1`.

Commands: `scripts\native.cmd -Action Build -Configuration Release`, `scripts\native.cmd -Action Test`, `python scripts/play.py start`, then `do` and `stop`. Stop the game before building, or the linker cannot replace the executable.

Open points:
- The launcher in `launcher/bin` was in use, so the new one is only in `out/launcher-check`. Close it and run `scripts\recomp.ps1 -Action Launcher`.
- Check the page with a physical keyboard and controller. `play.py do "key:57"` sends real keys when the PC is idle.
- The keyboard defaults have no comfortable menu navigation: arrow keys are the right stick (INPUT-01).

Campaign: the garage mission is complete and survives a restart (CAM-01 to CAM-05 in TEST-MATRIX.md). Continue from `logs/play-20261217-171358/profile` with `play.py start --profile <that folder>`.

Next: LAUNCH-01. Campaign play-through is left to the user; do not automate driving.

## Handover — 2026-12-17

The user is moving development to Claude Code. Read ../prompt.md for the complete implementation mandate, ../CLAUDE.md and ../AGENTS.md for workflow, and ../TODO.md and ../ROADMAP.md for live acceptance tracking.

The Xbox Release runtime has booted on RTX 5050 and isolated launcher sessions have exited successfully. Native Options visibility, complete gameplay, rendered-frame correctness, physical controllers, other GPU vendors, multiplayer, dedicated servers, co-op, and native PS3 gameplay remain unverified. See prompt.md section 2, COMPATIBILITY.md, NATIVE-SETTINGS.md and TEST-MATRIX.md for evidence and leads. Existing profiles and local assets must be preserved.

Start by inspecting current sources, test artifacts and tracker status. Reconcile P0–P5 with the detailed mandate, prioritize reproducible campaign/runtime failures and visible native Options while planning isolated launcher and multiplayer work. Keep all incomplete items unchecked. Update this file as work proceeds with changed files, commands, results, blockers and next actions. No runtime feature was implemented by this documentation handover.

