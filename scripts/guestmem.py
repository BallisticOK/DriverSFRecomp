"""Read guest memory of a running local DriverSFRecomp process, read-only.

  python scripts/guestmem.py dump 82000000 C00000 logs/research/image.bin
  python scripts/guestmem.py words 82AB5950 8
"""
import ctypes
import ctypes.wintypes as wt
import json
from pathlib import Path
import struct
import sys

k = ctypes.WinDLL("kernel32", use_last_error=True)
k.OpenProcess.restype = wt.HANDLE
k.ReadProcessMemory.argtypes = [wt.HANDLE, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]


class Guest:
    def __init__(self, pid=None):
        if pid is None:
            state = Path(__file__).resolve().parent.parent / "logs/play-session.json"
            pid = json.loads(state.read_text())["pid"]
        self.handle = k.OpenProcess(0x0410, False, pid)
        if not self.handle:
            raise OSError("Process unavailable")
        # The runtime logs this fixed virtual base at startup.
        self.base = 0x100000000
        if len(self.raw(self.base + 0x82000000, 4)) != 4:
            raise OSError("Guest image not found")

    def raw(self, address, size):
        buffer, done = ctypes.create_string_buffer(size), ctypes.c_size_t()
        k.ReadProcessMemory(self.handle, address, buffer, size, ctypes.byref(done))
        return buffer.raw[:done.value]

    def read(self, address, size):
        out = b""
        while len(out) < size:  # Page by page, so a hole reads as zeros.
            here = address + len(out)
            count = min(size - len(out), 0x1000 - (here & 0xFFF))
            part = self.raw(self.base + here, count)
            out += part + b"\0" * (count - len(part))
        return out


if __name__ == "__main__":
    guest = Guest()
    address, size = int(sys.argv[2], 16), int(sys.argv[3], 16)
    if sys.argv[1] == "dump":
        Path(sys.argv[4]).write_bytes(guest.read(address, size))
    else:
        data = guest.read(address, size * 4)
        for i in range(0, size, 4):
            print(f"{address + i * 4:08X}", *(f"{w:08X}" for w in struct.unpack(f">{min(4, size - i)}I", data[i * 4:i * 4 + 4 * min(4, size - i)])))
