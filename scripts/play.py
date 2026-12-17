"""Drive the native game from scripts, in an isolated profile, and capture frames.

Input goes to the title's own XInput call through an opt-in shared file, so the
game window does not need focus and no host key is sent. It does not exercise
keyboard, mouse or controller drivers. Test those separately.

  python scripts/play.py start --profile copy
  python scripts/play.py do "start:200 wait:2000 down a shot:menu"
  python scripts/play.py do "rt=255,lx=-12000:1500 shot:turn"
  python scripts/play.py stop

Step syntax: names and axis assignments joined with commas, then an optional
duration in milliseconds (default 120). A 180 ms release follows each press.
Use "+" at the end of the duration to keep the input held. Prefix a step with
p2/ (to p4/) for another player slot, and "pads:2" to connect two pads.
"key:57" (or "key:A0+26") presses real keys by hexadecimal virtual key code. It
briefly gives the game focus, so it refuses while someone is using the PC.
"testkey:57" feeds only the key capture of PC SETTINGS and needs no focus.
"""

import argparse
import ctypes
import ctypes.wintypes as wt
import datetime
import json
import mmap
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parent.parent
# A second name allows two copies at once, for multiplayer tests.
STATE = ROOT / "logs" / f"play-session{os.environ.get('DRIVERSF_PLAY_SESSION', '')}.json"
BUTTONS = {"up": 1, "down": 2, "left": 4, "right": 8, "start": 0x10, "back": 0x20,
           "l3": 0x40, "r3": 0x80, "lb": 0x100, "rb": 0x200,
           "a": 0x1000, "b": 0x2000, "x": 0x4000, "y": 0x8000}
AXES = {"lx": 0, "ly": 1, "rx": 2, "ry": 3}
BLOCK, SLOT = struct.Struct("<4sIII"), struct.Struct("<IIHBB4h")
kernel32, user32 = ctypes.windll.kernel32, ctypes.windll.user32


def alive(pid):
    handle = kernel32.OpenProcess(0x1000, False, pid)
    if not handle:
        return False
    name, size = ctypes.create_unicode_buffer(1024), wt.DWORD(1024)
    code = wt.DWORD()
    kernel32.GetExitCodeProcess(handle, ctypes.byref(code))
    kernel32.QueryFullProcessImageNameW(handle, 0, name, ctypes.byref(size))
    kernel32.CloseHandle(handle)
    # Guard against a reused process ID.
    return code.value == 259 and Path(name.value).name.lower() == "driversfrecomp.exe"


def session():
    if not STATE.exists():
        sys.exit("No session. Use start.")
    return json.loads(STATE.read_text(encoding="utf-8"))


def find_window(pid):
    found = []

    @ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)
    def visit(hwnd, _):
        owner = wt.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and user32.IsWindowVisible(hwnd):
            rect = wt.RECT()
            user32.GetClientRect(hwnd, ctypes.byref(rect))
            if rect.right > 100:
                found.append(hwnd)
        return True

    user32.EnumWindows(visit, 0)
    return found[0] if found else None


def capture(pid, path):
    from PIL import Image
    user32.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
    hwnd = find_window(pid)
    if not hwnd:
        raise RuntimeError("Game window not found")
    rect = wt.RECT()
    user32.GetClientRect(hwnd, ctypes.byref(rect))
    width, height = rect.right, rect.bottom
    gdi = ctypes.windll.gdi32
    for function in (gdi.CreateCompatibleDC, gdi.CreateCompatibleBitmap, gdi.SelectObject,
                     user32.GetDC):
        function.restype = ctypes.c_void_p
    screen = ctypes.c_void_p(user32.GetDC(None))
    dc = ctypes.c_void_p(gdi.CreateCompatibleDC(screen))
    bitmap = ctypes.c_void_p(gdi.CreateCompatibleBitmap(screen, width, height))
    old = ctypes.c_void_p(gdi.SelectObject(dc, bitmap))
    user32.PrintWindow(hwnd, dc, 3)  # Client area, full composition content.
    header = struct.pack("<IiiHHIIiiII", 40, width, -height, 1, 32, 0, 0, 0, 0, 0, 0)
    pixels = ctypes.create_string_buffer(width * height * 4)
    gdi.GetDIBits(dc, bitmap, 0, height, pixels, ctypes.create_string_buffer(header, 64), 0)
    gdi.SelectObject(dc, old)
    gdi.DeleteObject(bitmap)
    gdi.DeleteDC(dc)
    user32.ReleaseDC(None, screen)
    image = Image.frombuffer("RGB", (width, height), pixels.raw, "raw", "BGRX", 0, 1)
    image.save(path)
    return image


class Pads:
    def __init__(self, path):
        self.file = open(path, "r+b")
        self.map = mmap.mmap(self.file.fileno(), 96)

    def connect(self, count):
        for slot in range(4):
            offset = BLOCK.size + slot * SLOT.size
            self._update(lambda o=offset, s=slot: struct.pack_into("<I", self.map, o, int(s < count)))

    def _update(self, change):
        sequence = struct.unpack_from("<I", self.map, 8)[0]
        struct.pack_into("<I", self.map, 8, (sequence + 1) | 1)
        change()
        struct.pack_into("<I", self.map, 8, ((sequence + 1) | 1) + 1 & 0xFFFFFFFF)

    def key(self, code):
        struct.pack_into("<I", self.map, 12, code)

    def write(self, slot, buttons=0, lt=0, rt=0, axes=(0, 0, 0, 0)):
        offset = BLOCK.size + slot * SLOT.size
        connected, packet = struct.unpack_from("<II", self.map, offset)
        self._update(lambda: SLOT.pack_into(self.map, offset, connected, packet + 1 & 0xFFFFFFFF,
                                            buttons, lt, rt, *axes))


def press_key(pid, codes, hold=0.12):
    info = (wt.DWORD * 2)(8, 0)
    user32.GetLastInputInfo(info)
    # Our own key presses count as input too, so remember the last one.
    idle = (kernel32.GetTickCount() - info[1]) & 0xFFFFFFFF
    if idle < 60000 and info[1] != press_key.last:
        sys.exit(f"PC in use {idle / 1000:.0f} s ago. Real key not sent.")
    hwnd = find_window(pid)
    if user32.GetForegroundWindow() != hwnd:
        user32.keybd_event(0x87, 0, 0, 0)  # F24, so Windows allows the change.
        user32.SetForegroundWindow(hwnd)
        user32.keybd_event(0x87, 0, 2, 0)
        time.sleep(0.3)
    if user32.GetForegroundWindow() != hwnd:
        sys.exit("Could not focus the game. Real key not sent.")
    for code in codes:
        user32.keybd_event(code, user32.MapVirtualKeyW(code, 0), 0, 0)
    time.sleep(hold)
    for code in reversed(codes):
        user32.keybd_event(code, user32.MapVirtualKeyW(code, 0), 2, 0)
    time.sleep(0.2)
    user32.GetLastInputInfo(info)
    press_key.last = info[1]


press_key.last = None


def parse_pad(text):
    buttons, lt, rt, axes = 0, 0, 0, [0, 0, 0, 0]
    for part in text.split(","):
        if "=" in part:
            name, value = part.split("=")
            value = int(value)
            if name == "lt":
                lt = value
            elif name == "rt":
                rt = value
            else:
                axes[AXES[name]] = value
        else:
            buttons |= BUTTONS[part]
    return buttons, lt, rt, tuple(axes)


def command_start(args):
    if STATE.exists() and alive(session()["pid"]):
        sys.exit("A session is already running.")
    binary = ROOT / f"out/build/win-amd64/{args.configuration}/DriverSFRecomp.exe"
    run = ROOT / "logs" / ("play-" + datetime.datetime.now().strftime("%Y%m%d-%H%M%S"))
    profile = run / "profile"
    run.mkdir(parents=True)
    source = {"copy": ROOT / "profile", "fresh": None}.get(args.profile, Path(args.profile))
    if source:
        # The title cache is large and rebuilt on demand.
        shutil.copytree(source, profile, ignore=None if args.cache else shutil.ignore_patterns("driver-sf-cache"))
    else:
        profile.mkdir()
    config = run / "test.toml"
    config.write_text(f"""[gpu]
driver = "{args.backend}"
frame_limit = {args.cap}
resolution_scale_x = {args.scale}
resolution_scale_y = {args.scale}
[ui]
fullscreen = false
window_width = {args.width}
window_height = {args.height}
video_mode_refresh_rate = {args.refresh}
[hid]
mnk_mode = true
background_input = false
""", encoding="utf-8")
    if args.config:
        shutil.copyfile(args.config, config)
    control = run / "control.bin"
    control.write_bytes(BLOCK.pack(b"DSFC", 1, 0, 0) + SLOT.pack(1, 1, 0, 0, 0, 0, 0, 0, 0)
                        + SLOT.pack(0, 0, 0, 0, 0, 0, 0, 0, 0) * 3)
    env = dict(os.environ, DRIVERSF_TEST_CONTROL=str(control), DRIVERSF_MENU_CONSOLE=str(run / "console.txt"),
               DRIVERSF_FRAME_TELEMETRY="1")
    for item in args.env:
        key, value = item.split("=", 1)
        env[key] = value
    command = [str(binary), f"--title.game_root={ROOT / 'assets'}", f"--app.config_file={config}",
               f"--app.user_root={profile}", f"--app.log_root={run}", "--log.file_name=runtime"]
    command += args.arg
    with open(run / "stdout.log", "wb") as out, open(run / "stderr.log", "wb") as err:
        process = subprocess.Popen(command, cwd=binary.parent, env=env, stdout=out, stderr=err,
                                   creationflags=0x00000200 | 0x00000008)
    STATE.write_text(json.dumps({"pid": process.pid, "run": str(run)}), encoding="utf-8")
    print(f"pid={process.pid} run={run}")


def command_do(args):
    state = session()
    pid, run = state["pid"], Path(state["run"])
    pads = Pads(run / "control.bin")
    for step in " ".join(args.steps).split():
        if not alive(pid):
            sys.exit(f"Game exited before step {step}")
        name, _, value = step.partition(":")
        if name == "wait":
            time.sleep(int(value) / 1000)
        elif name == "shot":
            path = run / f"{datetime.datetime.now():%H%M%S}-{value or 'frame'}.png"
            image = capture(pid, path)
            if args.sheet:
                args.images.append((value, image))
            print(path)
        elif name == "key":
            press_key(pid, [int(code, 16) for code in value.split("+")])
        elif name == "testkey":
            pads.key(int(value, 16))
            time.sleep(0.15)
            pads.key(0)
            time.sleep(0.2)
        elif name == "pads":
            pads.connect(int(value))
        else:
            slot = 0
            if name[:1] == "p" and name[2:3] == "/":
                slot, name = int(name[1]) - 1, name[3:]
            hold = value.endswith("+")
            pads.write(slot, *(parse_pad(name) if name != "none" else ()))
            time.sleep(int(value.rstrip("+") or 120) / 1000)
            if not hold:
                pads.write(slot)
                time.sleep(0.18)
    if args.sheet and args.images:
        from PIL import Image, ImageDraw
        columns = min(3, len(args.images))
        width, height = 640, 360
        rows = -(-len(args.images) // columns)
        sheet = Image.new("RGB", (columns * width, rows * height))
        for i, (label, image) in enumerate(args.images):
            tile = image.resize((width, height))
            ImageDraw.Draw(tile).text((6, 4), label, fill=(0, 255, 0))
            sheet.paste(tile, (i % columns * width, i // columns * height))
        path = run / f"{datetime.datetime.now():%H%M%S}-sheet.png"
        sheet.save(path)
        print("SHEET", path)


def command_menu(args):
    """Run menu API calls in a -MenuTrace build and print their results."""
    run = Path(session()["run"])
    log = run / "stdout.log"
    offset = log.stat().st_size
    (run / "console.tmp").write_text("\n".join([str(time.time_ns()), *args.calls]) + "\n")
    os.replace(run / "console.tmp", run / "console.txt")
    time.sleep(0.6)
    for line in log.read_bytes()[offset:].decode("utf-8", "replace").splitlines():
        if "MenuConsole" in line:
            print(line[line.index("MenuConsole"):])


def command_stop(args):
    state = session()
    pid = state["pid"]
    if not alive(pid):
        print("already exited")
        return
    handle = kernel32.OpenProcess(0x101001, False, pid)
    hwnd = find_window(pid)
    if hwnd:
        user32.PostMessageW(hwnd, 0x0010, 0, 0)
    forced = kernel32.WaitForSingleObject(handle, args.timeout * 1000) != 0
    if forced:
        kernel32.TerminateProcess(handle, 1)
        kernel32.WaitForSingleObject(handle, 5000)
    code = wt.DWORD()
    kernel32.GetExitCodeProcess(handle, ctypes.byref(code))
    kernel32.CloseHandle(handle)
    print(f"exit={code.value} forced={forced} run={state['run']}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    start = commands.add_parser("start")
    start.add_argument("--profile", default="copy", help="copy, fresh, or a profile directory to copy")
    start.add_argument("--cache", action="store_true", help="also copy the title cache")
    start.add_argument("--backend", default="d3d12", choices=("d3d12", "vulkan"))
    start.add_argument("--configuration", default="Release")
    start.add_argument("--cap", type=int, default=60)
    start.add_argument("--scale", type=int, default=1)
    start.add_argument("--refresh", type=int, default=60)
    start.add_argument("--width", type=int, default=1280)
    start.add_argument("--height", type=int, default=720)
    start.add_argument("--config", help="copy this config instead, such as one a run saved")
    start.add_argument("--env", action="append", default=[])
    start.add_argument("--arg", action="append", default=[], help="extra native option, as --arg=--name=value")
    do = commands.add_parser("do")
    do.add_argument("steps", nargs="+")
    do.add_argument("--sheet", action="store_true", help="also write one contact sheet")
    do.set_defaults(images=[])
    menu = commands.add_parser("menu")
    menu.add_argument("calls", nargs="+", help="for example: SetObjectVisible i:1 o:5:ED2E09B8:Text.Name i:1")
    stop = commands.add_parser("stop")
    stop.add_argument("--timeout", type=int, default=20)
    args = parser.parse_args()
    {"start": command_start, "do": command_do, "menu": command_menu, "stop": command_stop}[args.command](args)


if __name__ == "__main__":
    main()
