# DriverSFRecomp

**Driver: San Francisco, running natively on modern Windows PCs.**

This is a fan-made preservation project. It takes the Xbox 360 version of *Driver: San Francisco* (2011) that **you already own**, translates its code into a native Windows program on your own PC, and adds proper PC settings, a launcher and a replacement for the online services that no longer exist. It is not an emulator you load a disc into: the result is a normal `.exe` built from your copy.

> **This repository does not contain the game.** There are no game files, no disc images, no keys and no translated game code here, and there never will be. You need your own copy. Please don't ask for, post or link to downloads of the game in issues or pull requests; they will be removed.

> **Work in progress.** The game boots, plays and saves, but it has not been finished from start to end on this build yet. Read [What works](#what-works) before you spend an evening on it.

---

## Contents

1. [What works](#what-works)
2. [What you need](#what-you-need)
3. [How to get the game](#how-to-get-the-game)
4. [Install, step by step](#install-step-by-step)
5. [Playing](#playing)
6. [Multiplayer](#multiplayer)
7. [If something goes wrong](#if-something-goes-wrong)
8. [Helping out](#helping-out)
9. [How it works](#how-it-works)
10. [Legal](#legal)

---

## What works

Last updated 17 December 2026. Full evidence for each line is in [docs/TEST-MATRIX.md](docs/TEST-MATRIX.md).

| Area | State |
|---|---|
| Start-up, menus, video, saving and loading | Working |
| Early campaign (first garage mission, economy, progress after a restart) | Working |
| Whole campaign, start to finish | **Not tested yet.** Reports wanted |
| Controller | Working |
| Keyboard | Driving inputs reach the game. Menu navigation by keyboard is unfinished |
| **PC Settings** page inside the game's own Options menu | Working |
| Launcher (graphics, display, input, save backups, logs) | Working. A redesign is planned |
| Split screen | Freedrive works with two controllers |
| LAN multiplayer | **Experimental.** Two copies on one PC play a match together: qualifying round, scores, main mode. Two separate PCs: not tested yet, reports wanted |
| Server list inside the game | Working. Open a server, see others, join |
| Internet list | A list server anyone can host is included. Playing a match over the internet is not tested yet |
| Dedicated servers (no player on that PC) | Planned |
| Direct3D 12 | Main renderer, tested on NVIDIA |
| Vulkan | Starts. Less tested |
| AMD and Intel graphics cards | Not tested yet. Reports wanted |
| DLSS, FSR, XeSS, frame generation | Planned |
| PlayStation 3 version | Planned |

## What you need

**A PC with**

- Windows 10 or 11, 64-bit.
- A Direct3D 12 graphics card. Development happens on an RTX 5050; the real minimum is not known yet.
- 16 GB of memory is recommended, because building the game's code is heavy work.
- About 40 GB of free disk space for the tools, your game files and the build.
- A controller is recommended for now.

**Your own copy of the game**

- The **Xbox 360** version of Driver: San Francisco. The PC, PS3, Wii and Mac versions do not work with this project.
- At the moment exactly one version of the game is supported. Its main file, `default.xex`, has this SHA-256 fingerprint (step 5 prints yours, so you can compare):

  ```
  FD55CBC87F2D5F9DA9023DB170965D1DC6E199F4A66BD35B35EE21D97DC64A7A
  ```

**Free tools** (the install steps cover these)

| Tool | Used for |
|---|---|
| [Visual Studio Build Tools](https://visualstudio.microsoft.com/downloads/), with "Desktop development with C++" | Windows SDK and libraries |
| [LLVM / Clang](https://github.com/llvm/llvm-project/releases) 22 or newer | The compiler |
| [CMake](https://cmake.org/download/) 3.25+ and [Ninja](https://ninja-build.org/) | Building |
| [.NET 10 SDK](https://dotnet.microsoft.com/download) | The launcher |
| [Git](https://git-scm.com/) | Getting and updating this project |

## How to get the game

Ubisoft removed Driver: San Francisco from digital stores years ago, so the practical way to own it is a **second-hand Xbox 360 disc**. It was a big release and is usually easy to find:

- local second-hand game shops, pawn shops and charity shops;
- online marketplaces such as eBay, Facebook Marketplace, CeX or Gumtree;
- retro game stores, in person or online.

Check these before you buy:

- The case says **Xbox 360**. The PC version is a different program and cannot be used.
- The disc is included and readable.
- You don't need the Uplay Passport code from the box. It only unlocked the original online mode, whose servers are gone.

If you bought it digitally on your Xbox 360 in the past, that copy is yours too, but only disc-based copies have been tested here.

### Getting the files off your disc

You need the contents of your own disc as normal files in a folder. An ordinary PC DVD drive usually cannot read Xbox 360 game discs, so people use either an Xbox 360 that can copy its own discs, or one of the few PC drives known to read them. The preservation group [Redump](http://wiki.redump.org/) documents compatible drives and methods. Laws about making a personal copy differ by country, so check yours.

When you have a disc image (`.iso`) **made from your own disc**, the tools in this project can unpack it; see step 4 below.

We can't help with copies you don't own.

## Install, step by step

You only have to do this once. Set aside an hour or so, most of it waiting.

### 1. Install the tools

Open **PowerShell** (press Start, type `powershell`, press Enter) and paste these one at a time:

```powershell
winget install Git.Git
winget install Kitware.CMake
winget install Ninja-build.Ninja
winget install LLVM.LLVM
winget install Microsoft.DotNet.SDK.10
winget install Microsoft.VisualStudio.2022.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"
```

Then **close PowerShell and open it again**, so it finds the new tools.

### 2. Download this project

Choose a folder with plenty of space. This example uses `D:\Games`:

```powershell
cd D:\Games
git clone https://github.com/BallisticOK/DriverSFRecomp.git
cd DriverSFRecomp
```

### 3. Download the recompiler

This gets the [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) 0.15.0 from its own release page and verifies it:

```powershell
powershell -ExecutionPolicy RemoteSigned -File scripts\setup-sdk.ps1
```

### 4. Add your game files

The game's files go into a folder called `assets` inside the project, keeping their original folder structure. The file `default.xex` must end up directly inside it:

```
DriverSFRecomp\
  assets\
    default.xex      <- must be exactly here
    (all the other files and folders from the disc)
```

If you have a disc image made from your own disc, this unpacks it:

```powershell
.sdk\rexglue-0.15.0\win-amd64\bin\rexglue.exe vfs dump "D:\path\to\your-own-disc.iso" assets
```

### 5. Check that everything is ready

```powershell
scripts\native.cmd -Action Check
```

It should end with **`Preflight passed.`** If not, it lists exactly what is missing. Also compare the `XEX SHA-256` line with the fingerprint under [What you need](#what-you-need). If it differs, you have another version of the game. It may build, but the fixes here are written for this one version and it will probably not work; please open an issue with the fingerprint and the region on the box.

### 6. Build the game

```powershell
scripts\native.cmd -Action Codegen -Configuration Release
scripts\native.cmd -Action Build -Configuration Release
```

The first command translates the code from your `default.xex`. The second one compiles it. The first build takes a while and uses the whole processor; later ones are much faster.

### 7. Play

```powershell
scripts\native.cmd -Action Launcher
```

This builds and opens the launcher. Press **Play**.

### Updating later

```powershell
git pull
scripts\native.cmd -Action Codegen -Configuration Release
scripts\native.cmd -Action Build -Configuration Release
scripts\native.cmd -Action Launcher
```

Your saves and settings are kept.

## Playing

**PC Settings.** In the game, open **Options** and choose **PC Settings**. Resolution, window mode, frame limit, graphics and other PC options are in the game's own menu. Some take effect straight away, and the page says which need a restart. [docs/NATIVE-SETTINGS.md](docs/NATIVE-SETTINGS.md) explains each one.

**Default keyboard controls**

| Key | Action |
|---|---|
| W / S | Accelerate / brake |
| A / D | Steer |
| R / T | Left stick up / down |
| Enter | Start |

You can change these on the launcher's **Input** page.

**Saves** are in the `profile` folder. The launcher's **Profiles** page makes checked backups and restores them. Back up before you try a new version.

**Split screen.** Connect two controllers. Player two presses Start to join.

## Multiplayer

The original online mode needed three services that no longer work: Xbox LIVE sign-in, Ubisoft's game server and Uplay Passport. This project doesn't connect to any of them. It answers those checks on your PC and replaces the session service with its own, so the game's **own** lobby, playlists and match code can run again.

**This part is experimental and off by default.** To try it on a home network, every PC needs its own build, and you start the game from PowerShell like this:

```powershell
$env:DRIVERSF_LAN = "1"
$env:DRIVERSF_PLAYER_NAME = "YourName"
scripts\native.cmd -Action Run -Configuration Release
```

Then choose **Online Multiplayer**, **Find Public Match**. This page is now a server list:

| Row | What it does |
|---|---|
| Quick Match | Joins any open match, or starts one |
| Open a Server | Choose the modes. Your server appears on everybody's list and stays open while you wait |
| *Name* 1/8 | Somebody's server. Select it to see the mode and ping, press A to join |

The list updates by itself. Some team modes need four players; the game tells you how many are missing.

- Allow the game through Windows Firewall on **private** networks when asked. It uses UDP ports 1000, 3075, 10000 and 10002.
- If PCs don't see each other, or you use a virtual LAN program, list the other players' addresses first: `$env:DRIVERSF_LAN_PEERS = "192.168.1.20,192.168.1.21"`.
- Your server has your player name. For another name: `$env:DRIVERSF_SERVER_NAME = "Friday Night Tag"` (24 characters).
- Everyone needs the same version of this project.

### Playing over the internet

**The safe way today is a virtual LAN program** such as Tailscale, ZeroTier or Radmin VPN. Everyone joins the same virtual network, and you list each other's virtual addresses in `DRIVERSF_LAN_PEERS`.

**An internet server list** is also included, for communities that want one. One person runs it on a PC or a rented server. It is a small program and needs no game files:

```powershell
scripts\native.cmd -Action ListServer
```

On Linux: `clang++ -std=c++23 -O2 src/list_server.cpp src/server_directory.cpp -o list_server && ./list_server`

That machine needs UDP port 3076 open. Every player then sets its address before starting the game:

```powershell
$env:DRIVERSF_LIST_SERVER = "list.example.org"
```

Know this before you use it:

- Whoever opens a server must forward UDP ports 1000, 3075, 10000 and 10002 to their PC.
- Anyone who asks the list gets the **IP addresses of open servers**. The list keeps nothing else, forgets a server 30 seconds after it closes and writes no addresses to disk.
- The game's network code is from 2011 and traffic is not encrypted. Open a server only for people you trust, and close the ports afterwards.
- There is no official list server yet, and a full match this way has not been tested.

**Still to come:** adding a server by address inside the game, passwords, and a dedicated server program that runs a match without anyone playing on that PC.

Technical notes are in [docs/MULTIPLAYER.md](docs/MULTIPLAYER.md).

## If something goes wrong

| Problem | Try this |
|---|---|
| "running scripts is disabled on this system" | Use the commands exactly as written above. `native.cmd` takes care of this for you |
| `Missing: Original Xbox 360 game data` | `default.xex` isn't directly inside `assets`. Check for an extra folder in between |
| `Missing: Clang 22 or newer` | Install LLVM, then open a new PowerShell window |
| `Missing: x64 Visual Studio …` | Install Build Tools with "Desktop development with C++" ticked |
| Build stops with "out of memory" | Close other programs and run the Build command again. It continues where it stopped |
| "Generated code fingerprint is missing or mismatched" | Run the Codegen command again, then Build |
| Black screen or crash at start | Update your graphics driver, then try the other renderer on the launcher's Graphics page |
| A crash while playing | Please [report it](#reporting-a-problem). The log has what we need |

### Reporting a problem

Open an [issue](https://github.com/BallisticOK/DriverSFRecomp/issues) with:

1. what you did, what you expected and what happened;
2. your graphics card, driver version and Windows version;
3. the newest file from the `logs` folder. Look through it first: it can contain folder names from your PC;
4. a screenshot, if it's something you can see.

Never attach game files, `default.xex`, anything from the `generated` folder, or your save if you'd rather keep it private.

## Helping out

You don't need to be a programmer. The most useful things right now are:

- **Playing the campaign** and reporting how far you get.
- **Testing on AMD and Intel graphics cards**, ultrawide screens, and 120 Hz or faster displays.
- **Trying LAN play** with two or more PCs.
- **Code**: [TODO.md](TODO.md) is the ordered list of work and [ROADMAP.md](ROADMAP.md) explains what "done" means for each stage.

For code changes:

1. Fork the project and make a branch.
2. Make your change. Comments in hooks should say what the original function does and how you know.
3. Run the tests: `scripts\native.cmd -Action Test`.
4. Open a pull request that says what you tested and on what hardware. "Builds, not tested in game" is a fine answer, as long as it's said.

**Never commit** game files, anything from `assets` or `generated`, keys, or code taken from leaked sources. The `.gitignore` covers the usual folders, but please check `git status` first.

### Project layout

| Folder | What's in it |
|---|---|
| `src/` | Our own code: fixes, the PC Settings page, multiplayer |
| `launcher/` | The Windows launcher (C#) |
| `scripts/` | Setup, build, test and diagnostic scripts |
| `tests/` | Unit tests that run without the game |
| `docs/` | Findings, test results and design notes |
| `assets/`, `generated/`, `profile/`, `logs/`, `out/`, `.sdk/` | Created on your PC and never uploaded |

## How it works

1. **Static recompilation.** [ReXGlue](https://github.com/rexglue/rexglue-sdk), which builds on years of work by the [Xenia](https://xenia.jp/) project, reads the PowerPC code in your `default.xex` and writes equivalent C++. Clang turns that into a Windows program.
2. **A runtime** provides what the console's operating system and graphics chip used to: files, threads, sound, input, and Direct3D 12 or Vulkan rendering.
3. **Hooks.** The files in `src/` replace or wrap individual original functions to fix problems and add features. That is how the PC Settings page can be a real page in the original menu instead of an overlay.

## Legal

This is an unofficial, non-commercial fan project. It is not affiliated with or endorsed by Ubisoft, Microsoft or Sony. *Driver* and *Driver: San Francisco* are trademarks of their owners.

Only original code written for this project is published here. You must supply your own legally obtained copy of the game, and the program built from it is for your own use: **don't share your build**, because it contains translated game code.

Thanks to the ReXGlue and Xenia developers, and to [driver-tools](https://github.com/Fireboyd78/driver-tools) and [DriverSF360](https://github.com/Yeethan69/DriverSF360) for public research into the game.
