"""Read-only metadata inventory; never extracts or distributes title content."""
import json
import pathlib
import re
import struct
import zipfile
from collections import Counter


def parse_sfo(data):
    """Read bounded, non-executable SFO identity fields."""
    if len(data) < 20 or data[:4] != b'\x00PSF':
        raise ValueError('invalid SFO header')
    version, key_start, data_start, count = struct.unpack_from('<4I', data, 4)
    if count > 4096 or not 20 + count * 16 <= key_start <= data_start <= len(data):
        raise ValueError('invalid SFO table bounds')
    result = {'sfo_format_version': version}
    for i in range(count):
        key_offset, fmt, length, capacity, offset = struct.unpack_from('<HHIII', data, 20 + i * 16)
        key_pos = key_start + key_offset
        value_pos = data_start + offset
        if key_pos >= data_start or length > capacity or value_pos + capacity > len(data):
            raise ValueError('invalid SFO entry bounds')
        key_end = data.find(b'\x00', key_pos, data_start)
        if key_end < 0:
            raise ValueError('unterminated SFO key')
        key = data[key_pos:key_end].decode('ascii')
        if key in {'TITLE', 'TITLE_ID', 'APP_VER', 'VERSION', 'CATEGORY', 'PS3_SYSTEM_VER'} and fmt == 0x0204:
            result[key] = data[value_pos:value_pos + length].rstrip(b'\x00').decode('utf-8', errors='replace')
    return result


def parse_self_header(data):
    """Inspect clear SELF and embedded ELF header metadata only."""
    if len(data) < 112 or data[:4] != b'SCE\x00':
        raise ValueError('invalid SCE header')
    version, flags, kind, meta_offset, header_size, data_size = struct.unpack_from('>IHHIQQ', data, 4)
    _, app, elf, phdr, shdr, segments, version_info, control, control_size, _ = struct.unpack_from('>10Q', data, 32)
    report = {'sce_version': version, 'flags': flags, 'type': kind, 'metadata_offset': meta_offset,
              'declared_header_bytes': header_size, 'declared_data_bytes': data_size,
              'elf_header_offset': elf, 'program_header_offset': phdr, 'section_header_offset': shdr}
    if not 112 <= elf <= len(data) - 64 or data[elf:elf+6] != b'\x7fELF\x02\x02':
        raise ValueError('no bounded big-endian ELF64 header')
    etype, machine, _, entry, _, _, _, ehsize, phentsize, phnum, shentsize, shnum, _ = struct.unpack_from('>HHIQQQIHHHHHH', data, elf + 16)
    if ehsize != 64 or phentsize != 56 or phnum > 128 or phdr + phnum * phentsize > min(header_size, len(data)):
        raise ValueError('invalid ELF program header bounds')
    report['elf'] = {'type': etype, 'machine': machine, 'entry': hex(entry), 'section_count': shnum, 'program_headers': []}
    for i in range(phnum):
        ptype, pflags, offset, vaddr, paddr, filesz, memsz, align = struct.unpack_from('>II6Q', data, phdr + i*phentsize)
        report['elf']['program_headers'].append({'type': hex(ptype), 'flags': pflags, 'file_offset': offset,
                                               'vaddr': hex(vaddr), 'file_bytes': filesz, 'memory_bytes': memsz, 'alignment': align})
    return report

root = pathlib.Path(__file__).resolve().parents[1]
generated = root / "generated/default/DriverSFRecomp_init.cpp"
source = root / ".sdk/rexglue-source-0.15.0/src"
imports = sorted(set(re.findall(r"\b__imp__(\w+)", generated.read_text(encoding="utf-8"))))
network = [name for name in imports if re.match(r"(NetDll_|XNet|XLive|XSession|XUser|XSocket|XOnline|XMarketplace)", name, re.I)]
sdk_sources = {}
for path in source.rglob("*.cpp"):
    if not any(x in path.name.lower() for x in ("net", "user", "live", "session")):
        continue
    text = path.read_text(encoding="utf-8", errors="replace")
    for name in network:
        if re.search(r"\b(?:__imp__)?" + re.escape(name) + r"(?:_entry)?\b", text):
            sdk_sources.setdefault(name, []).append(str(path.relative_to(source)).replace("\\", "/"))
archives = []
for path in sorted((root / "assets/PS3").glob("*.zip")):
    with zipfile.ZipFile(path) as archive:
        files = [i for i in archive.infolist() if not i.is_dir()]
        interesting = []
        for entry in files:
            name = pathlib.PurePosixPath(entry.filename)
            if name.name.upper() in ("EBOOT.BIN", "PARAM.SFO", "PS3_DISC.SFB") or name.suffix.lower() in (".self", ".sprx", ".pkg"):
                item = {"path": entry.filename, "bytes": entry.file_size}
                if name.name.upper() in ("EBOOT.BIN", "PARAM.SFO"):
                    try:
                        with archive.open(entry) as stream:
                            if name.name.upper() == 'EBOOT.BIN':
                                header = stream.read(65536)
                                item['header_hex'] = header[:4].hex()
                                item['self'] = parse_self_header(header)
                            elif entry.file_size <= 1048576:
                                item['sfo'] = parse_sfo(stream.read(1048577))
                    except (RuntimeError, OSError, zipfile.BadZipFile, ValueError, struct.error) as error:
                        item["header_error"] = str(error)
                interesting.append(item)
        archives.append({"archive": path.name, "file_count": len(files), "uncompressed_bytes": sum(i.file_size for i in files), "extensions": dict(Counter(pathlib.PurePosixPath(i.filename).suffix.lower() for i in files).most_common(12)), "entrypoints_and_modules": interesting})
report = {
    "xbox_import_count": len(imports),
    "network_imports": [{"name": name, "sdk_source_mentions": sdk_sources.get(name, [])} for name in network],
    "xbox_modules": [{"name": p.name, "bytes": p.stat().st_size} for p in sorted((root / "assets").glob("*.xex"))],
    "ps3_archives": archives,
    "limitations": "Source mentions do not establish implementation or functionality. No archive extraction, decryption or network service calls performed."
}
output = root / "logs/compatibility-inventory.json"
output.parent.mkdir(exist_ok=True)
output.write_text(json.dumps(report, indent=2), encoding="utf-8")
print(f"{len(imports)} Xbox imports; {len(network)} networking/user imports; {len(archives)} PS3 archives; report {output}")
