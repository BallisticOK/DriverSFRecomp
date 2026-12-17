# Original game settings integration

## Scope and current status

The original Options page (main menu: Extras > Options, and the pause menu) has a **PC SETTINGS** row. It replaces the label of the "Social Options" row, which is still available as the last row inside. Everything is drawn by the title's own page. There is no overlay and no game resource is modified.

| Category | Rows |
| --- | --- |
| Display | Mode, window size, frame cap, VSync, monitor, hide cursor |
| Graphics | Renderer, render scale, texture filter, anti-aliasing, aspect, shader loading |
| Audio | Master volume, mute, mute in background, force stereo |
| Multiplayer | Community online on or off. Names and addresses are in the launcher |
| Controls | Pad vibration, two deadzones, background input, share all pads, mouse camera, mouse speed, 24 key bindings |

The page shows six rows, one of them the title's own, so there is room for five categories.

Controls: A or left/right changes a value, Y applies and saves, B goes back, and leaving discards unapplied edits. Settings that need a restart show RESTART GAME. Keyboard input as a whole can only be switched off in the launcher, so a player cannot lock themselves out.

## Implementation

- `src/pc_settings.*` is the model: staging, apply with rollback, key conflicts. It has no title dependency. Tests are in `tests/`.
- `src/native_options.*` drives the page through the title's menu functions. `src/test_control.*` and `scripts/play.py` automate it.
- `src/native_menu_trace.cpp` traces the menu functions. It is only compiled with `-MenuTrace`.

### Menu scripting ABI of this build

- Registration table at `0x82AB5750`: 189 entries of {name, min arguments, max arguments, function}.
- Call: r3 context, r5 end of the argument cells, r6 count. A cell is 16 bytes and starts with {type, value}. Types: 1 integer, 3 float, 7 string, 8 pointer to string, 11 object reference; 2 and 4 point to integer and float variables.
- Object reference: {kind, cached pointer, menu, name, 0}. Kinds: 2 scene, 5 object, 6 text resource, 11 button list.
- Context: +4 menu, +28/+32 scene override (flag `0x00100000`), +36/+40 result. The pad diagram is a nested scene and can only be found through that override.
- Functions: UpdateTextResource `824FB730`, SetObjectVisible `824FC668`, SetObjectResource `824FCB60`, GetCurPage `824EF678`, GetCurrentButtonIndex `82501AF0`, ButtonSelect `82505F90`, ButtonEnable `825066B0`, ButtonGetObject `82506EC0`, DoAction `824FF840` (11 plays a sound), Menu::Update `824CE670`.
- Text resources: 40-byte entries, name at +4, data at +28. In the data, the text size is at +48 and the text at +52. Text is cut to that size, and some page labels hold only 14 characters. The PC rows therefore borrow the unused `PauseMenu_Options_*` resources.
- A text object is aligned when its resource changes, not when the text changes. Rows are bound to their own resource and back to force this.

### Settings details

- Frame cap writes `gpu.frame_limit` and `gpu.vblank_rate`. The title waits for the guest vblank, so a cap above 60 has no effect without the second one.
- `gpu.driver`, `apu.force_stereo` and `hid.shared_pads` are refused by the registry while the game runs. They are written to the config file for the next start.

## Build-specific evidence (earlier research)

Statements below that the menu is not extended describe the state before this work.

### Retail menu navigation and Windows reference

- Ubisoft's [Xbox 360 controller guide](https://static2.cdn.ubi.com/manuals/driver/360/driver_360_controller_manual.pdf), page 2, identifies Start as Menu in both driving and Shift modes. A is Shift and RB is Rapid Shift. The current recomp keyboard bindings are Return/X for Start, Space/semicolon for A, and 3 for RB.
- The [Xbox 360 retail manual](https://manuals.plus/m/90690fff10988c653b7bcff83dd394a65e050712140af527c2257003faa15b65.pdf), page 3, shows Options inside the main-menu Extras screen. The other retail route is Start during gameplay, then Options; [contemporary player guidance](https://gamefaqs.gamespot.com/boards/948814-driver-san-francisco/60288964) confirms the Sound submenu there. The current recomp has not yet demonstrated either route end to end.
- The [original Windows version](https://www.wsgf.org/dr/driver-san-francisco/en) exposes Settings > Video, including resolution. Its locally supplied frontend archive is the reference for a native PC graphics category, with its original controls, navigation and apply/discard behavior.
- Run `python scripts/inspect-native-options.py` to reproduce the read-only comparison of both local frontend archives. The JSON output identifies exact strings and aligned candidate references, relative to their SDF4 sections. No title resources are extracted or edited. On the supplied archives, the Xbox and PC SDF4 versions are 0xAB (big-endian) and 0xAD (little-endian), respectively.
- Both archives contain `MainMenu_Options`, `PauseMenu_Options`, `Options_UpdateSettings`, `UserMessage` and `ChangePage`. The PC archive additionally contains `PC_Video`, `Text.PC_Video`, `PC_Video_GraphicsQuality`, `PC_Video_Fullscreen`, `PC_Video_Vsync`, `PC_Video_AntiAliasing`, `PC_ResolutionChage`, `PC_ApplyVideoSettings`, `PC_DiscardVideoSettings` and `PC_VideoSettingsChanged`. These are the original identifiers, including the spelling of ResolutionChage. They are evidence of a PC settings implementation; string matches alone do not establish executable callback signatures or a complete scene definition.
- Build the PC category into the existing Xbox `MainMenu_Options` and `PauseMenu_Options` structures. Use the Windows controls as a layout and interaction reference, translate resource references to the Xbox SDF4 format, and route supported settings to the shared registry. Preserve sound, controls, subtitles, language, vibration and storage options. The initial frame-cap control must be visible and selectable before expanding to renderer, scale, filtering and display options. Do not expose advanced rendering controls before their renderer implementations work.

Initial target: Xbox 360 title `5553087E`, media `2F510839`, version `0.0.0.2`, executable SHA-256 `FD55CBC87F2D5F9DA9023DB170965D1DC6E199F4A66BD35B35EE21D97DC64A7A`.

- The original `Install/menusmaster.sp` is 862,512 bytes and begins with `0F F5 12 ED`, the XCTD magic documented in ReXGlue's `src/kernel/xboxkrnl/xboxkrnl_io_info.cpp`. The original `Install/gui.sp` is 18,254,362 bytes.
- The SDK currently returns `X_STATUS_INVALID_PARAMETER` for `XFileXctdCompressionInformation`. Determine the game's actual compression and file-access expectations before changing this behavior. A successful status with fabricated fields is not a valid fix.
- The locally available PC menu archive has a CHNK header and contains strings for Controls, audio volume, pause scenes and display width/height. These are leads for investigation. Its resources and callback addresses cannot be assumed compatible with the Xbox build.
- ReXGlue supports title-scoped VFS overlays and generated code hooks. These allow locally generated modifications without replacing the original dump.
- The loaded Xbox executable exposes native GUI callbacks in a 16-byte registration table. The `UserMessage` entry at `0x82AB5950` points to `0x824F8790` and accepts 4–127 arguments. `ChangePage` is registered at `0x82AB5960` and points to `0x824F8968`. The sound-volume and display-dimension callbacks are also identified by the executable probe.
- `UserMessage` receives the guest context in r3, the end of the 16-byte argument array in r5, and the argument count in r6. The frame-limit dispatcher accepts the exact command `DriverSF.PC.FrameLimit`, followed by `get` or one of 0, 30, 60, 90, 120, 144, 165, or 240. It uses the SDK settings registry and persists via `SaveSettings`, with rollback on failure. Existing messages are forwarded unchanged.
- The Xbox frontend archive contains big-endian SDF4 menu data inside the `SDFF`/`SDFD` chunk. The PC archive contains a native video settings page and PC-specific apply/discard callbacks, but cannot safely be substituted into the Xbox title. Native menu structure and script editing remain required.

## Runtime verification

The 85-second copied-profile run `logs/smoke-d3d12-20261217-140815-325/` applied the documented Rapid Shift, Shift and Start button sequence through the opt-in guest input test. Boot and the dispatcher self-test passed, 17 real GUI callback events were logged, and the process exited with code 0. No native page-load event was observed. The test did not establish access to Options, and the shutdown warnings remain. The original profile was not used for writes.

Run `scripts/smoke-test.ps1 -Backend d3d12 -Seconds 45 -CopyProfile -CaptureWindow -NativeMenuSelfTest -NativeMenuTrace` using an appropriate PowerShell execution policy. The self-test exercises the exact dispatcher using a synthetic guest argument array and the actual settings registry. The trace records up to 256 real calls through `UserMessage` and `ChangePage`, forwarding all existing calls unchanged.

The Release build and 45-second copied-profile D3D12 smoke test passed (`logs/smoke-d3d12-20261217-123454-823/`). The synthetic frame-cap test read 0, set and read 60, rejected 999 and restored 0. The real title generated 104 `UserMessage` trace entries, including native button events. The window responded and exited with code 0. Shutdown still reported a guest-thread timeout and an indirect GPU packet failure. A window capture was produced, but visual review was unavailable. Neither a visible PC settings control nor a live user-driven frame-cap change has been verified.

## Not available

Temporal upscaling, frame generation and additional graphics features remain unavailable until their implementations and supported hardware are verified.
