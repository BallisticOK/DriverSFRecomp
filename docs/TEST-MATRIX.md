# Verification matrix

Record the build, input fingerprint, backend, driver, profile, date, logs and observed result for every run. A responsive window is a boot result only. Screenshots, input response and mission progression establish gameplay separately.

| Area | Acceptance test | Current evidence |
|---|---|---|
| Build | Clean local Release generation/link and executable fingerprint match | Passed on supported Xbox 360 dump. Debug links; Debug runtime not run |
| D3D12 | Native adapter, title execution and actual rendered game frame | NVIDIA RTX 5050 boot; opening objective text captured; broader gameplay unverified |
| Vulkan | Same boot and rendered frame requirements | NVIDIA RTX 5050 backend initialized; responsive window at 20 seconds; frame not verified |
| AMD / Intel | Both supported APIs tested on real adapters, correct rendering and sustained play | Hardware test pending |
| Keyboard | Accelerator, brake, steer, Shift, camera and menus respond to remapped bindings | Launcher config implemented and self-tested; gameplay pending |
| Controller | Independent slots, vibration, deadzone, reconnect and focus | Config controls implemented; device testing pending |
| Campaign | New game, tutorial, each chapter, free roam and ending | Opening objective observed; progression pending |
| Saves | Save known mission state, restart and resume exactly there | Autosave created; reload pending |
| Audio | Music, dialogue and SFX without distortion or dropouts | Pending |
| Shutdown | Normal exit, no guest thread timeout or GPU packet errors | Window close ended process; thread timeout and GPU packet errors remain |
| Settings | Launcher presets and changes persist, original menu reflects supported settings | Launcher control/TOML tests passed. PC SETTINGS in original Options passed with an automated pad; physical input pending |
| Display | 1080p/1440p/4K, ultrawide and 30/60/120 Hz without pacing or physics regression | Boot requests tested; 60/120 title FPS measured; visual and physics tests pending |
| Upscaling | Each supported vendor SDK improves image/performance; HUD and camera cuts correct | Pending |
| Frame generation | Verified generated frames, stable pacing, measured latency and fallbacks | Pending |
| Split-screen | Two independent players complete a match with correct HUD/cameras | Pending |
| LAN | Two PCs discover, join, play, reconnect and finish a match | Pending |
| Online | Independent clients matchmake, host/join private sessions and complete matches | Pending |
| PS3 | PPU/SPU/RSX runtime boots and completes the campaign from supported original dump | Editions identified; runtime pending |
| Distribution | Clean Windows installation builds from supported user dump; no original assets or generated title code included | Isolated source rebuild passed on development PC; separate machine pending |

## PC SETTINGS in the original Options page — 2026-12-17

RTX 5050, driver 621.47, Windows 11, title 5553087E / 2F510839 / 0.0.0.2. Copied profile, 1280x720 unless noted. Input is `scripts/play.py`, which feeds the title's own XInput call. Frames were reviewed visually.

| ID | Check | Result | Artifact |
|---|---|---|---|
| PCS-01 | Row in the main-menu Options page, all five categories, alignment, values, pad diagram hidden | PASS | `logs/play-20261217-170604/`, `logs/play-20261217-165055/` |
| PCS-02 | Same in the pause menu during Story, then resume the game | PASS | `logs/play-20261217-165242/` |
| PCS-03 | Live window change 1280x720 to 1920x1080 | PASS, captured size changed | `logs/play-20261217-165242/` |
| PCS-04 | Restart-only change shows RESTART GAME and is saved | PASS (render scale, renderer) | `logs/play-20261217-165242/`, `logs/play-20261217-170604/` |
| PCS-05 | B discards unapplied edits, original labels and diagram return | PASS | `logs/play-20261217-165242/` |
| PCS-06 | Live frame cap 60 to 120 | PASS, 120.0 title FPS | `logs/play-20261217-170604/` |
| PCS-07 | Restart with the saved file: Vulkan, 120 cap and key bindings are active, file unchanged | PASS | `logs/play-20261217-170720/` |
| PCS-08 | Key rebinding: set, swap on conflict, cancel, save | PASS with a harness key. Physical keyboard NOT RUN | `logs/play-20261217-170604/` |
| PCS-09 | The original Social Options popup opens from its row | PASS | `logs/play-20261217-165055/` |
| PCS-10 | Release build without trace code | PASS | `logs/play-20261217-171113/` |
| PCS-11 | Settings model unit tests (`scripts/native.cmd -Action Test`) | PASS | console |
| PCS-12 | Launcher reads and rewrites the in-game file format | PASS, self-test exit 0 | `out/launcher-check/` |
| PCS-13 | Simulation speed at 120 FPS | PASS for a 3 s Shift camera move: same end position as at 60. PASS for car acceleration, see CAM-03. Traffic speed and timed missions NOT RUN | `logs/play-20261217-165746/`, `logs/play-20261217-165909/` |
| PCS-14 | Menu sounds of the PC page | NOT RUN (calls are made, output not heard) | |
| PCS-15 | Effect of anti-aliasing, aspect, stereo, deadzone, mute, cursor, monitor and fullscreen rows | NOT RUN from this page | |

## Campaign progression — 2026-12-17

Release `77068d489593eb37`, D3D12, RTX 5050, driver 621.47, 1280x720, 1x. Profile copies only; harness pad input through `scripts/play.py`. Main run `logs/play-20261217-171358/`.

| ID | Test | Result | Artifact |
|---|---|---|---|
| CAM-01 | Story > Continue from a copy of the existing autosave reaches gameplay with its objective "Get to garage and buy a car" | PASS | main run |
| CAM-02 | Shift into traffic cars; steer, accelerate, brake, reverse, handbrake; HUD, pedestrians, traffic, WP awards | PASS, seen | main run |
| CAM-03 | Speed after 2 s of full throttle from standstill | PASS: 25, 25 mph at 60 FPS; 25, 26 mph at 120 FPS | main run |
| CAM-04 | Garage mission: tutorial card, car repaired at the hotspot, store, buy 159 TI (1,163 to 163 WP), achievement, exit cutscene, income (3,388 WP), stunt activity unlocked | PASS | main run, `172518` to `173017-sheet.png` |
| CAM-05 | Window close, full restart from that run's profile, Continue | PASS: resumes at the new activity objective, in Shift | `logs/play-20261217-173030/173147-sheet.png` |
| CAM-06 | D3D12 with a copy of the launcher configuration (2560x1440, 3x, fullscreen, vsync) and of the autosave; mission state checked visually | PASS. About 44 FPS in Shift at 98% GPU; the same spot at 2x holds 60 | `logs/play-20261217-173227/`, `logs/play-20261217-173354/` |
| CAM-07 | Sprint Activity 1: start from Shift, tutorial card, countdown, first gate, WP timer, failure screen, Restart | PASS up to gate 1. Activity completion NOT RUN | `logs/play-20261217-174213/` |
| CAM-08 | Pause > Quit to Main Menu, then window close | PASS, exit code 0 | `logs/play-20261217-174213/174821-sheet.png` |
| CAM-09 | Shutdown after the fence-wait fix, build `4e3301ff694f90c5`: boot D3D12 twice, boot Vulkan, gameplay D3D12 | PASS: 0.6 to 0.9 s, no "still running" thread. Before: about 2.7 s in most runs | `logs/play-20261217-174032/`, `174102`, `174131`, `174822` |
| CAM-10 | New game on an empty profile: opening cinematics, hand-over to the first mission, several waypoints | PASS up to there. Prologue not finished; the window was closed normally | `logs/play-20261217-174944/` |
| CAM-11 | Prologue completion, later missions, audio | NOT RUN, left to manual play | |

| LOC-01 | Split Screen with two harness pads: player two joins with Start, menu lists Competitive, Co-op, Freedrive | PASS | `logs/play-20261217-180123/180210-sheet.png`, `180251-sheet.png` |
| LOC-02 | Freedrive, Marin: two viewports and HUDs, throttle on one pad moves only that car | PASS, 30 FPS | `logs/play-20261217-180123/180349-sheet.png` |
| LOC-03 | Competitive and co-op modes, scoring, rematch, physical controllers | NOT RUN | |
| NET-T1 | Original online menu and lobby, the three dead checks answered locally | PASS | `logs/play-20261217-223055/` |
| NET-T2 | Two copies on one PC: search, join, lobby, spawn, 60 s qualifying, scores, main mode Tag over 4 minutes | PASS | `logs/play-20261217-215705/` |
| NET-T3 | One copy frozen for 2, 4 and 7 s during a match | PASS after the fix (was FAIL at 2 s) | `logs/play-20261217-223055/` |
| NET-T4 | Server list page: open a server, seen by the other copy with name, mode, players and ping, join | PASS | `logs/play-20261217-223055/` |
| NET-T5 | Unit tests: wire format, damaged packets, session trust, list server process | PASS | `scripts/native.cmd -Action Test` |
| NET-T5a | An opened server waits past the 120 s and 180 s limits; two copies find each other only through the list server and play | PASS on one PC | `logs/play-20261217-224514/` |
| NET-T6 | Host quits during Tag after 7 minutes: other copy becomes host, wins, results, next round | PASS | `logs/play-20261217-230120/` |
| NET-T6a | Main mode decided by score, rejoin, chosen server disappears while joining | NOT RUN, needs people driving | |
| NET-T8 | Multiplayer on through the config only; switch in PC SETTINGS saves and asks for a restart; main menu with it off | PASS | `logs/play-20261217-231246/`, `logs/play-20261217-231531/` |
| NET-T7 | Two separate PCs; internet; delay and packet loss | NOT RUN, needs a second PC | |

The main run lasted 16 minutes and exited with code 0. Shutdown findings:
- Guest thread `82689570` is the title's render thread. On exit it spun in its D3D fence wait (`822BB268`, called from `822BCF30`), which makes no kernel call and so never saw the stop request. The hook on `822BB268` now checks for it.
- "indirect buffer failed to execute a packet" appears only on exit. The SDK's WAIT_REG_MEM returns failure when its GPU worker is told to stop. It is not a malformed packet, and no save or exit code is affected. The message is in the prebuilt SDK and remains.

## Test record — 2026-12-17

- Release launcher build succeeded with zero warnings and errors. `--self-test` returned 0 after adding escaped/empty keyboard binding round-trip coverage.
- Vulkan run `logs/vulkan-20261217-112420.stdout.log` used a separate test profile, windowed 1280×720 and keyboard-as-controller mode. NVIDIA RTX 5050 enumerated, Vulkan backend loaded, native title thread ran and window responded after 20 seconds. No game-frame capture or input assertions were performed. Window close terminated the process; shutdown logged a guest thread timeout and an indirect buffer packet error. The existing campaign profile was not used for this run.
- D3D12 profile-copy run `logs/reload-20261217-112643.stdout.log` remained responsive for 45 seconds with the copied autosave. The source and copied save hashes matched before and after the test. No mission reload was established; the logs did not show an autosave mount during this observation.
- Profile migration copied and SHA-256 verified all 23 files into `profile/`. The source under the Release directory remains unchanged.
- Automated boot smoke tests passed for D3D12 (20 seconds, `logs/smoke-d3d12-20261217-112914-117/`) and Vulkan (15 seconds, `logs/smoke-vulkan-20261217-113002-538/`). Neither establishes gameplay. The Vulkan JSON report confirms a responsive window, backend and adapter, and no forced termination. A native exit code was not available; the shutdown warnings remain. The initial D3D12 report contained extraneous PowerShell string metadata, fixed and verified in the subsequent Vulkan report.
- The 100-second D3D12 copied-profile run (`logs/smoke-d3d12-20261217-113519-217/`) mounted the autosave and captured a 1296 × 759 window image. Both original and test-copy autosaves retain SHA-256 `6822DFFFB6B268732E77932DBBC46D41AB12FB76EFF17933CD54C646B1045EBA`. The screenshot could not be visually reviewed; mission reload is unverified. The initially requested 8000 ms shutdown wait used an incorrect settings namespace and the log confirmed a 2000 ms wait.
- Corrected `runtime.terminate_timeout_ms` to 8000 ms for a 45-second D3D12 copied-profile experiment (`logs/smoke-d3d12-20261217-113908-173/`). Boot passed, native exit code was 0, and no forced termination occurred. Thread entry `82689570` still timed out after 8000 ms and two indirect-buffer packet failures occurred during shutdown. Increasing the wait did not resolve the fault; retain the normal 2000 ms default. The smoke test now keeps the process handle for reliable exit codes.
- Launcher Release build passed with zero warnings/errors and self-test exit code 0 after adding persistent asset selection, nested TOML sections, GPU device/adapter settings, experimental guest display timing and last-session diagnostics. Process-exit handling was consolidated to avoid activation racing with the exit callback. Interactive hardware settings and original menu integration remain unverified.

- Launcher Release build succeeded (0 warnings/errors), and the expanded self-test returned 0. It creates isolated WinForms controls and checks readable renderer/filter captions, both scale axes, window presets and config reload.
- Native Release rebuild succeeded. D3D12 12-second isolated-profile smoke test (logs/smoke-d3d12-20261217-115547-480/) confirmed the effective SDK settings hotkey is disabled in stdout/runtime logs, a responsive RTX 5050 window, exit code 0 and no shutdown warnings. No gameplay or original menu verification was performed; earlier longer-run shutdown warnings remain open.

- Key binding capture and validation, profile snapshots and restore passed isolated launcher self-tests; physical input and production-profile restore remain untested. The original profile was untouched.
- D3D12 copied-profile run `logs/smoke-d3d12-20261217-142214-838/` mounted an autosave twice during an 85-second run. The game frame was not visually reviewed. The synthetic native frame-limit callback test initially assumed a default cap of zero; corrected it to restore the actual starting value. D3D12 retest `logs/smoke-d3d12-20261217-142435-019/` passed. Original settings UI still requires verification.
- Vulkan `logs/smoke-vulkan-20261217-142846-994/` (1920x1080, 1x, requested 120 cap/120 Hz) and D3D12 `logs/smoke-d3d12-20261217-142922-125/` (2560x1440, 2x, requested 30 cap/30 Hz) both passed 20-second boot and synthetic native callback tests on RTX 5050. Vulkan exited cleanly; D3D12 still emitted guest-thread and GPU packet shutdown warnings. No measured FPS, physics, visual quality or mission assertion. Original launcher configuration hash unchanged.
- Source-only package verified against entry names and SHA-256; clean-machine build pending. Read-only compatibility inventory generated in `logs/compatibility-inventory.json`.

- Launcher local JSON session reports retain allowlisted graphics settings, exit state, adapter and selected runtime warnings. Release build and synthetic nonzero-exit report reload passed; a genuine launcher-started report remains unverified.
- Vulkan ultrawide 3440x1440, 2x, 60 Hz/cap (`logs/smoke-vulkan-20261217-143330-820/`) and D3D12 3840x2160, 2x, 60 Hz/cap (`logs/smoke-d3d12-20261217-143536-018/`) passed 18/25-second boot tests. Captured outer windows were 3456x1479 and 3856x2199 respectively; visual aspect ratio and internal render resolution were not established. Sampled peak process working sets were about 678 and 577 MiB. Both exited 0 with shutdown warnings.
- Opt-in SDK frame telemetry passed on D3D12 1080p, 1x, cap 60 (`logs/smoke-d3d12-20261217-143957-160/`) and Vulkan 1080p, 1x, cap/guest rate 120 (`logs/smoke-vulkan-20261217-144041-321/`). D3D12 reached 1,138 title frames at 19.018 seconds, with late samples around 60 FPS and 16.66 ms. Vulkan reached 2,252 at 19.021 seconds, with sustained 120 FPS / 8.33 ms samples before dropping to 114 in the last sample. These are SDK title-frame statistics, not display-present or generated-frame measurements. Both exited 0 with warnings; no physics assertion. User config unchanged.
- Fresh source validation `out/validation/source-20261217-144206-895/validation.json` passed pinned SDK verification, preflight, local code generation, native Release build and fingerprint, launcher Release build (0 warnings/errors), and launcher self-test. Only the original entrypoint and cached SDK archive were copied locally into the new staging directory. No profile or prior generated source was copied. Original XEX SHA-256 unchanged. Separate machine testing remains open.
- Copied-profile keyboard test `logs/smoke-d3d12-20261217-144458-575/` confirmed the original title XInput wrapper receives Start (0x0010), right and left triggers at 255, and left-stick axes at +/-32767. All inputs released back to neutral. Slots 1–3 returned 0x48F (device not connected). Boot, frame telemetry and exit code 0 passed; shutdown warnings remain. OCR of the capture recognized the title-screen PRESS START text, and no GUI trace/page event occurred. Gameplay motion, pause-menu navigation and physical controller behavior remain open.
