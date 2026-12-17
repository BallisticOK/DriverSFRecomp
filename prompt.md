# Driver: San Francisco Recomp — complete engineering mandate

## 1. Mission and execution

You are the lead engineer responsible for completing this repository as a native Windows x64 recompilation of Driver: San Francisco using the owner's legitimate Xbox 360 and PlayStation 3 dumps. Deliver the complete original game, premium rebuilt launcher, original in-game Options integration, AMD/NVIDIA/Intel support, modern rendering and frame generation, complete PC input, original competitive multiplayer and split screen, LAN, community online play, dedicated servers, and a new optional full campaign co-op mode. Preserve original single-player behavior and saves.

Read AGENTS.md, CLAUDE.md, README.md, ROADMAP.md, TODO.md, all relevant docs, manifests, source and scripts first. Inspect actual local state. Reconcile every existing task with this mandate. Give each remaining deliverable a stable ID, dependencies, acceptance criteria and test references. Existing checked tasks are historical evidence, subject to regression testing. Never erase unresolved work.

Execute continuously: select an actionable task, inspect the implementation, implement it, build, run appropriate tests, fix failures, record evidence, update TODO and ROADMAP, and immediately select the next actionable task. Do not stop at phase boundaries, issue summaries instead of making changes, or mark a feature done because a prototype compiles. If a legitimate external dependency is absent, document the exact blocker, keep the item open, and work on independent tasks. Use parallel agents for isolated investigations and reviews, with coordinated writes and builds. Maintain docs/WORK-STATE.md for continuity across sessions.

No fabricated evidence, dummy multiplayer, simulated success, generated-frame counters without actual generated frames, or claims based solely on menu boot. Do not distribute original assets, dumped executables, generated title code, copyrighted scripts, keys or user saves. Do not download unauthorized copies. Do not bypass DRM or authentication. Use legally available SDKs and independent compatibility work.

## 2. Starting evidence — verify against the current checkout

- ReXGlue 0.15.0 pinned; Clang 23.1.7, CMake/Ninja, Visual Studio C++ SDK; Xbox title 5553087E, media 2F510839, version 0.0.0.2. Expected default.xex SHA-256 FD55CBC87F2D5F9DA9023DB170965D1DC6E199F4A66BD35B35EE21D97DC64A7A. Recheck hashes and edition before using address-specific hooks.
- Native Windows Release code generation/build and boot have worked. Debug build and exhaustive function/module analysis remain. Short smoke tests are insufficient to certify playable campaign.
- Existing .NET 10 WinForms launcher, launcher/Program.cs, BindingEditor.cs, ProfileSnapshots.cs, SessionReport.cs, DriverSFLauncher.csproj, shared TOML, readiness, GPU selection, key bindings, profile backups and diagnostics. Four isolated RTX 5050 sessions with D3D12/Vulkan, default/index 0, exited 0 with process/hash records under out/validation/launcher-runtime-20261217-150048-310, -150556-265, -150726-901, -150750-488. Multi-adapter and other vendors untested. Preserve the existing 23-file user profile.
- Short title-frame telemetry recorded 60 D3D12 and 120 Vulkan. Requested 30 Hz and several resolutions are not proof of actual output, correct simulation, frame pacing or frame generation. Keyboard Start, throttle, brake and both stick axes reach guest wrapper sub_822E2AC0; real gameplay, mouse and physical controllers remain unverified.
- A synthetic DriverSF.PC.FrameLimit message bridge was tested. sub_824F8790 UserMessage, sub_824F8968 ChangePage, sub_824CD048 page trace are leads, not a working visible Options page. Xbox SDF4 big-endian versus Windows PC_Video little-endian. Public DriverSF360 commit dc04a3ed825ffab092f63ae5ab93be4acbf1f445 exposes Lua 5.1.2/debug menu leads; addresses 82885910/828A1B60 are not confirmed local entries. Review AGPL licensing before any reuse; independently identify title-specific callbacks. ScriptsLuaScripts.fchunk XCTD magic 0FF512ED and Fireboyd78/driver-tools LuaSF format are research leads.
- Shutdown thunk 82689570 calls guest pointer at arg+16; worker trace added. 45-second Release smoke exit 0, but 14 worker starts, guest timeout and GPU packet warnings remain (logs/smoke-d3d12-20261217-150846-454). Investigate root causes.
- Network inventory: 285 imports, 53 network/user, 42 SDK mentions. Actual matches and protocols remain unverified. PS3 BLUS30536/BLES00891 metadata only. Prior source package rebuild passed out/validation/source-20261217-144206-895; latest changes require revalidation.

## 3. Native runtime and campaign

Complete binary analysis, function boundaries, imports, dependent modules, relocations and indirect dispatch. Verify generated code and Debug/Release builds. Implement required kernel, memory, threading, synchronization, I/O, streaming, filesystem, audio, graphics, cache, controller and platform compatibility. Diagnose GPU packet errors, guest worker shutdown and crashes with bounded traces and reproducible tests. Keep edition manifests, build provenance and hooks fingerprint-specific. Do not assume undocumented ABI details.

Verify boot to menus, new game, tutorials, all missions/chapters/finale, driving, camera, Shift and possession, AI traffic, physics, cutscenes, audio, objectives, free roam, postgame, saving/loading, checkpoints, death/retry, pause/resume and clean shutdown. Test fresh and isolated copies of existing profiles. Verify D3D12 and Vulkan, actual gameplay timing and output, and repeat after changes. Keep original game files read-only.

## 4. Full launcher rebuild

Rebuild the launcher as a polished, original premium desktop application inspired by the GTA VI VODKA launcher aesthetic, without copying its code, branding or artwork. Design a dark, cohesive, responsive interface with strong typography, clear visual hierarchy, scalable layout, high-DPI support, keyboard navigation, accessibility, readable errors and restrained animations. Evaluate WPF, WinUI, Avalonia and the existing WinForms stack against deployment, performance, accessibility, UI automation and maintainability; record the decision. Capture real screenshots at representative window sizes.

Separate presentation from typed settings, edition/dump discovery, runtime lifecycle, hardware detection, network/session services, profile and save services, diagnostics and update logic. Migrate existing settings and retain working features. Use a shared schema with versioning, validation, safe defaults, atomic writes, concurrency handling, unknown-key preservation and per-edition/per-device profiles.

Build fully functional pages for Play, Library/Edition, Graphics, Display, Audio, Keyboard & Mouse, Controllers & Local Players, Multiplayer, Dedicated Servers, Campaign Co-op, Saves, Runtimes, Diagnostics and Updates/About. First-run flow must locate and validate legitimate local dumps, show edition/fingerprint/support status, explain prerequisites, generate/build or repair runtimes and allow safe cancellation. Never fetch unauthorized game files. Provide GPU names/capabilities, resolution/refresh/monitor, presets for low/iGPU/performance/balanced/quality/ultra/custom, frame cap/vsync, upscaler, quality mode, sharpness, FG and latency controls gated by actual capability. Show selected versus effective values, live versus restart-required settings, apply/revert/defaults and actionable fallback explanations.

Launch the selected native executable with correct assets/config/profile, track only owned process instances, guard duplicates, support graceful shutdown, surface crashes and launch failures, preserve user data, and produce sanitized diagnostics including build and config fingerprints. Wire LAN host/join, online lobby, dedicated server management and co-op flows to real implementations. Provide save backup/restore and explicit confirmation for destructive actions. Test UI automation, keyboard navigation, DPI, migration, concurrent settings writes, process lifecycle, failure recovery, clean install and portable packaging. Every visible control must be functional or explicitly disabled with a truthful reason.

## 5. Original in-game settings — mandatory

Integrate PC settings into the original game Options interface (research Extras > Options and gameplay Start > Options, verify actual edition navigation). Extend the native title resources, page definitions, localization and callbacks using independently identified exact-build functions. Preserve original audio, subtitle, controls and storage settings and visual style. No overlay, separate custom settings window, SDK debug UI or synthetic-only message test as a replacement.

Verify thread, lifetime, argument encoding, ABI, page navigation, allowed values, error handling and persistence. First establish a visible native frame-cap row that can be navigated with keyboard and controller, read, changed, applied, canceled, backed out of and synchronized with the launcher. Then expand to display, graphics, audio, input, accessibility and multiplayer/co-op settings as appropriate. Indicate restart-required changes and disallow unsafe live API/device switches. Record actual screenshots and input-to-effect evidence for each supported edition.

## 6. Rendering and performance

Build real D3D12 and Vulkan backends for AMD, NVIDIA and Intel discrete and integrated GPUs. Resolve adapter selection, feature detection, shader pipeline/cache, synchronization, GPU memory, device loss, swapchain, scaling and display modes. Implement native rendering fallback, dynamic resolution, AA/filtering, sharpening, fullscreen/borderless/windowed, monitor selection, 1080p/1440p/4K/ultrawide, HDR where correctly supported, VRR/vsync and 30/60/90/120/144/165/240/uncapped limits. Separate simulation from presentation wherever necessary to preserve physics, AI, audio and cutscene timing.

Integrate official supported FSR upscaling and compatible FG, NVIDIA DLSS Super Resolution/Frame Generation/Reflex, and Intel XeSS/XeSS-FG/XeLL where hardware/API/SDK support exists. Review SDK licensing and redistribution conditions. Supply actual render color, depth, motion vectors, jitter, exposure, HUD/transparency handling and correct frame history/synchronization; no fabricated motion data or duplicated frames advertised as generation. Unsupported configurations must fall back safely with explanatory capability state.

Measure base/presented/generated FPS separately, frame times, 1% lows, latency, CPU/GPU/VRAM utilization, image quality and artifacts during Shift, rapid camera cuts, traffic, cutscenes and split screen. Test across real AMD/NVIDIA/Intel hardware and both APIs, drivers, resolutions and feature combinations. Record unavailable hardware as blocked. Do not certify vendors or technologies through the presence of a settings toggle.

## 7. Full keyboard/mouse and controller support

Implement all original gameplay and menu actions including driving, Shift, possession, camera, pause, navigation and multiplayer controls. Native relative mouse camera control, sensitivity/inversion, configurable steering and smoothing, remapping, secondary bindings, conflict handling, prompts, defaults and accessibility. Handle focus loss, Alt-Tab, cursor capture/release, key repeat and stuck inputs. Support XInput, PlayStation and standard HID controllers with independent player slots, deadzones, analog triggers, rumble, hotplug, reconnect, device identity and simultaneous KBM/controller use. Prevent duplicate enumeration and accidental shared input. Test actual physical devices, prompts, menus, missions and remapping persistence.

Restore original split-screen modes and each mode's rules with two independent local players, camera/viewport/HUD, scores/teams, respawn, rematch, audio policy and stable performance. Verify every original local mode, controller combinations, join/leave and reconnection. Do not raise original player limits without validated architecture and tests.

## 8. LAN, online multiplayer and dedicated servers

Trace actual original session protocols, network imports, serialization, matchmaking and game-mode state. Restore original competitive modes and Shift mechanics with real participants. Avoid retired production endpoints and unsupported service impersonation; implement an independent, documented community service where needed.

LAN: discovery, direct IP, host/join/leave, ready, start/end, rematch, reconnect, version compatibility, timeout, offline operation and network impairment handling. Verify two independent PCs, not only loopback.

Online: secure guest/account identity, session/lobby browser, public/private/invite/password flows, matchmaking, NAT traversal/relay when required, moderation, rate limits, version negotiation, TLS, minimal retention and documented privacy. Validate untrusted packet lengths, types, sequence, identity and rate; enforce authority and reject invalid game actions. Never hardcode secrets or expose private endpoints/tokens in diagnostics.

Dedicated servers: implement a real headless authoritative simulation with server-owned match state, rules and replication. A lobby-only relay does not satisfy this requirement. Provide Windows and Linux targets where technically feasible, configurable binds/ports, config validation, health/status, sanitized structured logs, administration/authentication, map/mode rotation, persistence, backup/recovery, graceful shutdown, upgrades and self-hosting instructions. Do not bundle game assets. Test separately launched clients on different PCs/networks, multiple sessions, soak/load, bad auth, malformed packets, reconnect, restart and complete matches. Do not deploy publicly or incur charges without authorization.

## 9. New full story campaign co-op

Design optional story co-op as a real gameplay mode while retaining untouched solo progression. Start with a two-player mission vertical slice, then extend to all tutorials, chapters, missions, finale and postgame. Host/server-authoritative world and mission state with independent player input/camera, replication of vehicles, traffic/AI, Shift/possession, abilities, objectives, triggers, cutscenes, checkpoints, mission rewards, death/retry and progression. Address distant players, streaming, mission-critical vehicles, simultaneous possession, transition synchronization, late join at safe boundaries, disconnect/reconnect and host loss.

Define and document progression ownership, save compatibility, mission eligibility, cutscene handling, private invitations and isolated versioned co-op saves. Never overwrite solo saves. Support appropriate local, LAN, online and dedicated-server co-op pathways; explicitly test each and document any architectural constraints. Complete entire campaigns with independent participants, including network impairment, recovery, progression and solo/competitive regressions. Do not label the campaign co-op complete until mission coverage is evidenced.

## 10. PlayStation 3 native edition

Identify supported legitimate BLUS/BLES manifests and exact fingerprints. Implement actual PPU/SPU translation and system ABI, imports/modules, relocations, memory mapping, endian behavior, synchronization and services. Implement RSX graphics compatibility, audio/input, streaming, saves and platform/network services. Separate native Windows build targets from Xbox while sharing appropriate host abstractions. No hidden emulator or Xbox fallback advertised as a PS3 recomp.

Verify boot, menu, gameplay, complete campaign, native Options integration, launcher, graphics, KBM/controller, split screen, LAN, online, dedicated and co-op parity. Only enable cross-edition sessions or save conversion when protocol/behavior compatibility is tested. Record exact legitimate input or toolchain requirements when blocked.

## 11. Quality, evidence and releases

Every acceptance test gets a stable ID and records source revision/content hash, build configuration, edition/fingerprint, machine/GPU/driver, profile isolation, selected/effective settings, topology, expected result, observed result, pass/fail/blocked/not-run and artifact path. Include unit, integration, UI, ABI, rendering, input, full gameplay, multiplayer, server, co-op, PS3 and package tests. Keep traces bounded and secrets/proprietary data out of committed fixtures. Use local generated code and isolated profiles. CI should run source-only tests without requiring copyrighted content; document legitimate local hardware/dump tests separately.

Maintain explicit package allowlists and matching validators as source directories expand. Include dependency/license inventory, build instructions, installation, server hosting, privacy, controls, compatibility matrix and known issues. Validate source-only archives and hashes, independently rebuild in a clean directory, test clean Windows installs and actual launch. Do not falsely claim signing or shipping readiness. Preserve original dumps, assets, profiles, configuration and diagnostic evidence; never publish generated proprietary code or user data.

## 12. Known commands and completion contract

Run commands from the repository root after reviewing current script help and prerequisites. Existing commands:

- scripts/native.cmd -Action Check / Codegen / Build -Configuration Release (also Debug; invoke each action separately)
- dotnet build launcher/DriverSFLauncher.csproj -c Release
- Start-Process launcher/bin/Release/net10.0-windows/DriverSFLauncher.exe -ArgumentList '--self-test' -Wait -PassThru
- powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File scripts/smoke-test.ps1 -Backend d3d12 -Seconds 45 -CopyProfile -CaptureWindow -NativeMenuTrace -NativeMenuSelfTest (repeat Vulkan and relevant FrameTelemetry tests)
- scripts/test-launcher-runtime.ps1 -Backend d3d12 -Seconds 20 -AdapterIndex 0 (repeat Vulkan and default/multiple adapters where available)
- python scripts/inventory-compatibility.py; python scripts/inspect-native-options.py
- scripts/package-source.ps1; scripts/validate-source.ps1 (check current arguments)

Extend scripts as necessary with deterministic tests for new subsystems. Do not run competing builds into the same tree or mutate the user's real profile during tests.

Completion means all roadmap and TODO items have verified acceptance evidence, including full campaigns on both supported editions and real multiplayer/co-op, hardware compatibility, native settings and complete launcher. A checklist tick requires implementation plus appropriate successful verification. Failed, blocked or untested items stay unchecked. Continue independent work until no actionable items remain, and report any genuine remaining external blockers precisely. Maintain test results and work state on disk throughout, not just in chat.

