"""Read-only comparison of the original Xbox and Windows frontend resources.

Offsets are candidate references, not decoded Scry object definitions.
The output contains offsets, hashes and selected identifiers only.
"""

import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import zipfile


NAMES = (
    "MainMenu_Extras", "MainMenu_Options", "PauseMenu_Options",
    "PauseMenu_Options_Controls", "PauseMenu_Options_Volumes_Popup",
    "Options_UpdateSettings", "Options_StorageDevice", "PC_Video",
    "Text.PC_Video", "PC_Video_GraphicsQuality", "PC_Video_Fullscreen",
    "PC_Video_Vsync", "PC_Video_AntiAliasing", "PC_ResolutionChage",
    "PC_ApplyVideoSettings", "PC_DiscardVideoSettings",
    "PC_VideoSettingsChanged", "UserMessage", "ChangePage",
)


def inspect(data):
    if data[:4] != b"CHNK":
        raise ValueError("Expected a CHNK frontend archive")
    size, count = struct.unpack_from("<II", data, 4)
    if size != len(data) or count > (len(data) - 16) // 16:
        raise ValueError("Invalid CHNK length or entry count")
    sections = []
    for i in range(count):
        tag, offset, _, length = struct.unpack_from("<4sIII", data, 16 + i * 16)
        if offset > len(data) or length > len(data) - offset:
            raise ValueError("Chunk outside archive")
        if tag != b"SDFF":
            continue
        base = offset + 32
        if data[base:base + 4] != b"SDF4":
            raise ValueError("Unexpected SDFF payload")
        version = data[base + 4]
        endian = {0xAB: ">", 0xAD: "<"}.get(version)
        if endian is None:
            raise ValueError(f"Unknown SDF4 version {version:#x}")
        sdf = data[base:offset + length]
        refs = {}
        for name in NAMES:
            needle = name.encode("ascii") + b"\0"
            matches = []
            for match in re.finditer(re.escape(needle), sdf):
                pos = match.start()
                # Reject suffixes of longer identifiers such as Text.PC_Video.
                if pos and (chr(sdf[pos - 1]).isalnum() or sdf[pos - 1] in b"_."):
                    continue
                pointer = struct.pack(endian + "I", pos)
                candidates = [m.start() for m in re.finditer(re.escape(pointer), sdf)
                              if m.start() % 4 == 0]
                matches.append({"string": hex(pos), "pointer_candidates": [hex(p) for p in candidates]})
            if matches:
                refs[name] = matches
        sections.append({"base": hex(base), "version": hex(version),
                         "byte_order": "big" if endian == ">" else "little",
                         "identifiers": refs})
    if not sections:
        raise ValueError("No SDF4 sections found")
    return {"sha256": hashlib.sha256(data).hexdigest(), "size": len(data), "sections": sections}


def main():
    root = Path(__file__).resolve().parent.parent
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--xbox", type=Path, default=root / "assets/media/GUI_FrontEnd.fchunk")
    parser.add_argument("--pc-zip", type=Path, default=root / "assets/Win/Driver San Francisco RIP.zip")
    parser.add_argument("--output", type=Path, default=root / "logs/native-options-comparison.json")
    args = parser.parse_args()
    xbox = inspect(args.xbox.read_bytes())
    with zipfile.ZipFile(args.pc_zip) as archive:
        files = [n for n in archive.namelist() if n.replace("\\", "/").lower().split("/")[-1] == "gui_frontend.fchunk"]
        if len(files) != 1:
            raise ValueError("Expected exactly one PC GUI_FrontEnd.fchunk")
        pc = inspect(archive.read(files[0]))
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps({"xbox": xbox, "pc": pc}, indent=2) + "\n", encoding="utf-8")
    print(args.output)
    for name, result in (("Xbox", xbox), ("PC", pc)):
        identifiers = {key for section in result["sections"] for key in section["identifiers"]}
        print(name, " | ".join(sorted(identifiers)))


if __name__ == "__main__":
    main()
