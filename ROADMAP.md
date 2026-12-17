# Roadmap

## 0. Foundation
- [x] Select Xbox 360 and Windows x64 as initial targets.
- [x] Pin ReXGlue v0.15.0 and initialize its official project template.
- [x] Verify downloaded SDK against the release SHA-256.
- [x] Provide a preflight, code generation, build and run workflow.
- [x] Supply original Xbox 360 game files and fingerprint the executable.
- [x] Verify Clang 23.1.7, Ninja, and Windows C++ SDK.

## 1. Binary analysis and native build
- [x] Identify Xbox 360 title ID 5553087E, media ID 2F510839 and version 0.0.0.2.
- [ ] Complete executable layout and dependent XEX module analysis.
- [x] Run code generation (319 generated files, exit 0).
- [ ] Resolve function boundaries, jump tables and imports from binary evidence.
- [ ] Compile and link a debug executable with no unresolved functions.
- [x] Compile and link the Windows x64 Release executable.
- [x] Boot original translated code with D3D12 on NVIDIA RTX 5050.
- [x] Resolve the missing cache0/cache1 device mounts and verify cache file creation.
- [ ] Boot to the title menu and record logs.

## 2. Gameplay compatibility
- [ ] Validate graphics, shaders, audio, input, saves, and file streaming.
- [x] Observe opening gameplay objective text in a captured frame and creation of an autosave (driving and save reload remain unverified).
- [ ] Reach first playable mission and test driving and Shift.
- [ ] Test free roam, traffic, cutscenes, and campaign progression.
- [ ] Compare gameplay and visuals to the original console release.
- [ ] Complete the campaign with no known progression blockers.

## 3. PC improvements
- [x] Modern launcher dashboard and navigation, quick graphics presets, setup and runtime checks, executable verification and live diagnostics. Release launcher startup and self-test verified.
- [ ] Investigate high refresh rates without physics or mission regressions.
- [ ] Validate 1080p, 1440p, 4K, and ultrawide aspect ratios.
- [ ] Improve controller and keyboard support, configurable settings, and diagnostics.
- [x] Expose keyboard remapping, controller vibration, deadzones and shared-pad configuration in the launcher.
- [x] Verify launcher settings round-trip, including empty and escaped binding strings.
- [x] Point launcher and command-line launches at the shared `profile/` outside the build directory and timestamped runtime logs. Verify migration with SHA-256 and retain the original profile.
- [ ] Verify keyboard and controller driving, save reload, and clean shutdown in the game.
- [x] Collect isolated smoke-process CPU/memory samples and SDK title-frame counts, FPS and average frame timing.
- [ ] Profile GPU utilization, frame pacing, latency and representative gameplay workloads.
- [x] Verify an isolated native and launcher rebuild from the source-only package with the pinned SDK and user-supplied XEX.
- [ ] Repeat on a separate Windows machine and verify the distribution setup workflow.

No feature is marked complete until verified. The first playable milestone focuses on the Xbox 360 campaign.


## 4. Launcher and modern graphics
- [x] Build and self-test the Windows launcher and TOML settings editor.
- [x] Initialize Vulkan on NVIDIA RTX 5050 and observe a responsive native game window for 20 seconds (gameplay rendering remains unverified).
- [ ] Validate Direct3D 12 and Vulkan on AMD, NVIDIA and Intel adapters.
- [ ] Integrate FSR, DLSS and XeSS using validated renderer inputs.
- [ ] Integrate frame generation, frame pacing and latency controls.
- [x] Improve launcher settings readability with named renderer/filter options and render-scale/window-size presets; verify configuration round-trip.
- [x] Disable the SDK settings hotkey in the native runtime; verify the effective binding in a boot log.
- [ ] Expose settings through the original game menu and persist shared settings; see [native menu research](docs/NATIVE-SETTINGS.md).

## 5. Multiplayer
- [ ] Verify local split-screen and controller assignment.
- [ ] Verify LAN sessions, discovery and synchronization.
- [ ] Design and test community online services, matchmaking and private lobbies.

## 6. PlayStation 3
- [x] Identify PS3 disc editions BLUS30536 and BLES00891 from original metadata.
- [ ] Implement a separate PPU/SPU recompilation and PS3 system runtime.
- [ ] Implement RSX graphics compatibility and validate gameplay.

See [TODO.md](TODO.md) for the ordered work and [docs/TEST-MATRIX.md](docs/TEST-MATRIX.md) for acceptance tests. The SDK settings hotkey is disabled. The original game menu is the target for in-game PC options, with the launcher for prelaunch configuration.


## Current engineering checkpoints

- Key capture, binding validation and isolated profile snapshot/restore tests passed. Physical input and actual gameplay remain open.
- Source-only ZIP packaging, input fingerprint guard and isolated source rebuild verified; clean-machine validation remains open.
- RTX 5050 smoke tests cover 1080p, 1440p, 4K and ultrawide requests. SDK title-frame telemetry observed 60 FPS on D3D12 and 120 FPS on Vulkan; physics, displayed frames and visual correctness remain unverified.
- Keyboard Start, throttle, brake and left-stick directions reached the guest's XInput state. Physical controller and in-game effects remain open.
- Xbox boot networking calls and PS3 SELF/ELF/SFO metadata inventoried. See [compatibility research](docs/COMPATIBILITY.md) for renderer, network and PS3 next steps.
- Launcher local session reports, executable version display and registry-based GPU identification implemented and self-tested.

## 7. Expanded completion roadmap

The detailed product specification is [prompt.md](prompt.md). The implementation rules are [CLAUDE.md](CLAUDE.md) and [AGENTS.md](AGENTS.md). P0–P4 remain required; the following acceptance gates expand the original roadmap. Track granular IDs in TODO.md and keep the existing test matrix current. Gates are complete only when all corresponding acceptance tests pass.

- [ ] R7 — Complete launcher rebuild and migration (LAUNCH-01–04).
- [ ] R8 — Original Options integration with real visible controls and persistence (OPT-01–02). Xbox 360 page works in both menus; physical input, localization and PS3 remain.
- [ ] R9 — Cross-vendor graphics, actual upscaling/frame generation and presentation verification (GPU-01–03).
- [ ] R10 — Full KBM/controller support and original split-screen modes (INPUT-01–02, LOCAL-01).
- [ ] R11 — Original competitive LAN and community online multiplayer (NET-01–02).
- [ ] R12 — Headless authoritative dedicated servers and verified self-hosting (SERVER-01–03).
- [ ] R13 — Full optional story co-op, separate progression, and local/LAN/online/dedicated pathways (COOP-01–04).
- [ ] R14 — Native PS3 campaign and PC feature parity (PS3-01–02).
- [ ] R15 — Full regression, compatibility matrix, packaging and documented release readiness (QA-01–02, RELEASE-01).

Continue implementation across phases as dependencies permit. Record genuine blockers without checking off the affected gate, and advance independent tasks. No feature is certified merely by a prototype, smoke test or settings toggle.

