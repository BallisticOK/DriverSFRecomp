# Implementation backlog

Work in this order. Completion requires the corresponding evidence in `docs/TEST-MATRIX.md`. Existing saves and original dumps must remain intact.

## P0 — playable Xbox 360 campaign

- [x] Reproduce D3D12 boot with the current launcher configuration, then reload a copy of the existing autosave and verify mission state visually. Passed, CAM-06.
- [x] Add and run repeatable isolated-profile D3D12 and Vulkan boot smoke tests with fingerprint verification, bounded runtime and retained logs/JSON.
- [x] Verify keyboard Start, throttle, brake and four left-stick directions reach the original title XInput call. Input trace and isolated real keyboard smoke test passed.
- [ ] Validate their effects during gameplay, camera, Shift and menu navigation (done with the harness pad, CAM-02; keyboard still open). Confirm physical controller inputs and simultaneous keyboard/controller behavior.
- [x] Investigate shutdown guest thread 82689570 and indirect GPU packet errors. Compare normal in-game exit with window close. Thread fixed, GPU message explained, CAM-08 and CAM-09.
- [ ] Investigate missing `Device/Image`, XEX header and compression information calls; document the actual title behavior before implementing any kernel compatibility changes.
- [x] Complete the garage mission from a copied autosave and resume at the next objective after a restart (CAM-01 to CAM-05).
- [ ] Validate a new game through tutorial completion, free roam, the first chapter, cutscenes and checkpoint reload. Record progression blockers and exact logs.
- [ ] Test audio mix, dialogue, streaming, cache reuse and restart. Complete campaign and repeat on a clean profile.
- [x] Make persistent user data independent of build cleanup. All 23 existing files copied into `profile/` and SHA-256 verified; original retained as rollback.

## P1 — launcher and PC compatibility

- [x] Input page, configurable bindings, default reset, quoted TOML round-trip, original pause-menu guidance and timestamped logs.
- [x] Add key capture and invalid-binding feedback; parser and save rejection self-tests passed.
- [ ] Test physical keyboard capture, controller disconnect/reconnect and keyboard focus behavior.
- [x] Persist the asset directory independently of game settings. Expose Direct3D 12 adapter and Vulkan device indices, guest display timing and session exit/log diagnostics. Launcher build and settings self-test pass; hardware and timing behavior still require runtime validation.
- [x] Implement verified profile snapshots and rollback-safe restore; isolated backup, restore and tamper tests passed.
- [x] Add build/version display, readable GPU enumeration and persistent local session reports. Launcher and staged launcher self-tests passed.
- [ ] Verify reports from a genuine launcher-started session, exact adapter selection and full crash diagnostics.
- [x] Add opt-in title-frame and process telemetry. D3D12 60 and Vulkan 120 FPS title-frame samples verified on RTX 5050.
- [ ] Validate 30/60/120 Hz, resolution scaling, 1080p/1440p/4K, ultrawide, window modes and display changes. Check physics and timing.
- [ ] Run D3D12 and Vulkan on AMD, NVIDIA and Intel hardware. Collect driver versions, frame times, images and feature-specific failures.
- [x] Add readable graphics/filter names, render-scale and window-size presets; test actual launcher controls and raw TOML values.
- [x] Modern sidebar and Play dashboard, quick presets, PC readiness checks, runtime file status, executable verification, live log tail and graceful game close. Release build, launcher startup and extended self-test passed.
- [x] Disable the SDK settings hotkey in the runtime and verify the binding is empty.
- [x] Locate original pause-menu settings code and bridge supported PC options to the same config. Live and restart changes tested separately. No menu archive is modified.
- [x] Add allowlisted source-only packaging with archive entry and SHA-256 verification.
- [x] Rebuild from the source-only archive in a new directory with a verified SDK and user-owned entrypoint. Native and launcher builds and launcher self-test passed.
- [ ] Verify setup on a separate clean Windows machine. Ship only independently distributable project code and tools; generate title-dependent code locally from the user's own supported dump.

## P2 — advanced rendering

- [ ] Identify scene color, depth, motion vectors, camera jitter, exposure and HUD composition in the translated renderer. Verify resources with graphics captures.
- [ ] Implement a temporal-upscaling interface with native fallback, capability detection, presets and dynamic resolution controls.
- [ ] Integrate compatible FSR, DLSS and XeSS SDKs independently under their distribution terms. Validate artifacts, HUD, camera cuts and unsupported-hardware fallback.
- [ ] Integrate frame generation and latency controls with correct presentation timing. Verify generated frames, base FPS, latency, motion artifacts and menu behavior before exposing a feature as available.
- [ ] Evaluate HDR and accessibility options after SDR correctness is established.

## P3 — multiplayer

- [x] Inventory title imports and SDK source references (see `docs/COMPATIBILITY.md`).
- [x] Trace boot-time Xbox networking wrapper calls and player-slot polling without recording credentials or addresses.
- [ ] Trace actual multiplayer session protocols and validate local player requirements.
- [ ] Verify split-screen with independent controllers and player slots, camera/HUD separation and stable frame pacing.
- [ ] Implement and validate LAN discovery, connection, session lifecycle, synchronization and disconnect handling on two PCs.
- [ ] Design community-owned online service and client compatibility layer, private lobbies, matchmaking, authentication, NAT traversal and abuse prevention. Verify end-to-end using independent clients.
- [ ] Document hosting and privacy, compatibility, versioning and maintenance. Avoid depending on retired official endpoints.

## P4 — PS3 edition

- [x] Inventory supplied PS3 archive metadata and executable headers.
- [x] Inspect clear SELF, ELF64 program-header and PARAM.SFO metadata for the two PS3 disc editions.
- [ ] Analyze PPU/SPU executable/module layout from locally supported user dumps beyond public header metadata.
- [ ] Choose and implement PPU/SPU translation, PS3 system services and RSX graphics support as a separate runtime. Share launcher and PC feature interfaces where appropriate.
- [ ] Validate boot, campaign, save behavior and equivalent PC features using PS3-specific evidence. Assess multiplayer interoperability only after both versions are stable.

## P5 — Expanded product acceptance (Claude handover)

All items below remain open until implementation and acceptance evidence pass. See prompt.md for detailed requirements. Preserve and complete P0–P4 as well.

- [ ] LAUNCH-01 Evaluate desktop frameworks, document architecture and rebuild the premium VODKA-inspired original launcher with responsive high-DPI UI and accessible navigation.
- [ ] LAUNCH-02 Migrate shared versioned settings and per-edition/device profiles; verify atomic writes, unknown keys, validation and concurrent access.
- [ ] LAUNCH-03 Implement and test all launcher pages, first-run dump import/fingerprint/repair, hardware capability presets, live/restart settings and effective values.
- [ ] LAUNCH-04 Verify runtime ownership, startup/crash/shutdown/recovery, save backups, actual screenshots, UI automation and clean/portable installation.
- [x] OPT-00 (user requirement) One PC SETTINGS button in the original Options page that holds everything for PC. Xbox 360 build, main and pause menus, D3D12 and Vulkan, automated pad. See "PC SETTINGS" in docs/TEST-MATRIX.md.
- [ ] OPT-01 Expose visible frame cap in original Options, prove navigation, apply/cancel/persistence/launcher sync on supported editions.
  - Passed on Xbox 360 with the automated pad: navigation, live apply, discard, persistence over a restart. Launcher reads the saved format (self-test). Open: physical keyboard and controller, PS3 edition.
- [ ] OPT-02 Extend original Options to supported PC graphics/display/audio/input/accessibility/session settings with correct localization and restart behavior.
  - Done: display, graphics, audio, keyboard/mouse with rebinding, controller, restart notice. Open: translation of the PC labels, accessibility and session settings, long-session and 4-page stress checks.
- [ ] GPU-01 Verify D3D12/Vulkan on real AMD/NVIDIA/Intel discrete and integrated hardware with driver/capability matrix.
- [ ] GPU-02 Verify actual display modes, refresh, frame cap, VRR, HDR where supported and simulation independence.
- [ ] GPU-03 Verify real FSR/DLSS/XeSS upscaling, supported FG/latency integrations, correct render inputs, image quality and measured performance.
- [ ] INPUT-01 Implement and verify every keyboard/mouse gameplay/menu action, relative mouse, remapping, prompts, focus and persistence.
- [ ] INPUT-02 Verify physical XInput/PlayStation/HID controllers, slots, triggers, deadzones, rumble, hotplug and mixed KBM/controller use.
- [x] LOCAL-01a Split Screen opens for two players; Freedrive has separate viewports, HUDs and input (LOC-01, LOC-02).
- [ ] LOCAL-01 Restore and test every original split-screen mode with separate input, viewports, HUD, rules, scoring, respawn and rematch.
- [x] NET-01a Two copies on one PC find each other, join and play qualifying and a main mode (NET-T2, NET-T3).
- [x] NET-01b "Find Public Match" is a server list; players open servers from the game (NET-T4).
- [x] NET-01c Host leaving mid-match: migration, result, next round (NET-T6).
- [ ] NET-01e Finish a mode by score with people driving, rejoin, chosen server disappears while joining (NET-T6a).
- [x] NET-01d Multiplayer switch in PC SETTINGS; names, addresses and list server on the launcher's Multiplayer page (NET-T8).
- [ ] NET-01 Restore original competitive modes, LAN discovery/direct IP and session lifecycle using independent PCs and network impairment tests.
- [x] NET-02a Self-hostable internet server list with sender check, rate limit and documented privacy (NET-T5). Not deployed.
- [ ] NET-02 Implement real online identity, matchmaking, private/public lobbies, invitations, NAT/relay and secure authoritative session handling.
- [ ] SERVER-01 Implement headless authoritative dedicated match simulation and independently connected clients.
- [ ] SERVER-02 Add Windows/Linux targets where feasible, configuration, administration, health, logs, rotation, persistence, backup and graceful recovery.
- [ ] SERVER-03 Verify complete matches, multi-session load, invalid input/auth, reconnect, restart, deployment docs and private self-hosting.
- [ ] COOP-01 Design opt-in story co-op, authoritative state, independent players and separate versioned saves with documented progression policy.
- [ ] COOP-02 Implement two-player mission vertical slice with synchronized vehicles, Shift, AI, objectives, cutscenes, checkpoint/death and recovery.
- [ ] COOP-03 Extend co-op to all tutorials, chapters, missions, finale and postgame; prove full campaigns with independent participants.
- [ ] COOP-04 Verify local/LAN/online/dedicated co-op pathways, streaming, late join, reconnect/host loss, impairment and solo/competitive regressions.
- [ ] PS3-01 Implement genuine native PPU/SPU/RSX and PS3 system compatibility for fingerprinted supported dumps; verify complete campaign.
- [ ] PS3-02 Verify PS3 parity for original Options, launcher, graphics, input, split screen, LAN, online, dedicated and co-op; enable cross-edition play only after compatibility evidence.
- [ ] QA-01 Maintain stable acceptance IDs, test matrix, reproducible artifacts and docs/WORK-STATE.md; retest historical passes when affected.
- [ ] QA-02 Validate Debug/Release and full campaigns, clean-machine builds, vendor/device matrix, end-to-end multiplayer/co-op and failure recovery.
- [ ] RELEASE-01 Validate source-only archives, dependency/license inventory, clean rebuild/installation, controls, privacy, self-hosting and known-issues documentation.

