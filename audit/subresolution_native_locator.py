"""Read-only FC64 SubResolution locator, adapted from FarCry4-DLSS low_resolution.cpp.

Source: s1910238061/FarCry4-DLSS, revision 41debd3a869329e584679b3b53b0b9827950c0c93ff38e9b7a8922d947712647.
Copyright (c) 2026 the FarCry4-DLSS author (MIT).
License: ../licenses/FarCry4-DLSS-MIT.txt.
Never loads an image, opens a process, edits an XML profile or writes game memory.
A static signature and a plausible pointer slot are leads, NOT activation evidence.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct

from game_preflight import REQUIRED, MAX_FILE

# cmp dword ptr [rdx+60h], 0; mov r8d,[rdx+64h]; mov r9d,[rdx+68h]
READER = bytes.fromhex("83 7a 60 00 44 8b 42 64 44 8b 4a 68")
# mov rdx, qword ptr [rip+disp32]
LOAD = bytes.fromhex("48 8b 15")
EXECUTE = 0x20000000
READ = 0x40000000
WRITE = 0x80000000


def sections(data):
    """Minimal AMD64 PE section reader; raw padding is not mapped code."""
    def unpack(fmt, off):
        if off < 0 or off + struct.calcsize(fmt) > len(data):
            raise ValueError("truncated PE")
        return struct.unpack_from(fmt, data, off)
    if len(data) > MAX_FILE or data[:2] != b"MZ":
        raise ValueError("invalid PE input")
    pe, = unpack("<I", 0x3c)
    if pe < 0x40 or data[pe:pe+4] != b"PE\0\0":
        raise ValueError("invalid PE signature")
    machine, count, _, _, _, opt_size, flags = unpack("<HHIIIHH", pe+4)
    opt = pe+24
    if machine != 0x8664 or not flags & 0x2000 or not 1 <= count <= 96 or opt_size < 112:
        raise ValueError("expected AMD64 DLL")
    if unpack("<H", opt)[0] != 0x20b:
        raise ValueError("expected PE32+")
    image_size, headers_size = unpack("<II", opt+56)
    table = opt+opt_size
    if not 0 < headers_size <= len(data) or table+40*count > headers_size or image_size < headers_size:
        raise ValueError("invalid PE section table")
    result = []
    for i in range(count):
        at = table+40*i
        name = data[at:at+8].split(b"\0", 1)[0]
        virtual, rva, raw_size, raw = unpack("<IIII", at+8)
        attrs, = unpack("<I", at+36)
        span = max(virtual, raw_size)
        if not span or rva < headers_size or rva+span > image_size:
            raise ValueError("invalid virtual section")
        if raw_size and (raw < headers_size or raw+raw_size > len(data)):
            raise ValueError("invalid raw section")
        row = (name, rva, virtual, raw, raw_size, attrs)
        for _, other_rva, other_virtual, other_raw, other_size, _ in result:
            if rva < other_rva+max(other_virtual, other_size) and other_rva < rva+span:
                raise ValueError("overlapping virtual sections")
            if raw_size and other_size and raw < other_raw+other_size and other_raw < raw+raw_size:
                raise ValueError("overlapping raw sections")
        result.append(row)
    return result


def locate(data):
    table = sections(data)
    digest = hashlib.sha256(data).hexdigest()
    out = {
        "schema": 1, "fc64_sha256": digest,
        "known_build_sha256_matches": digest == REQUIRED["fc64.dll"],
        "reader_signature_matches": 0, "pointer_load_candidates": 0,
        "status": "reader_missing",
        "reader_rva": None, "pointer_load_rva": None, "settings_pointer_slot_rva": None,
        "candidate_fields": {"window_width": 0x20, "window_height": 0x24,
                             "enabled": 0x60, "width": 0x64, "height": 0x68},
        "instruction_boundaries_verified": False,
        "live_pointer_verified": False, "native_geometry_verified": False,
        "activation_allowed": False
    }
    # Require a unique signature across file-backed, mapped executable code.
    # Do not treat data or alignment padding as instructions.
    matches = []
    for name, rva, virtual, raw, raw_size, attrs in table:
        if not attrs & EXECUTE or attrs & WRITE:
            continue
        size = min(virtual, raw_size)
        end = raw+size
        pos = raw
        while pos < end:
            hit = data.find(READER, pos, end)
            if hit < 0:
                break
            out["reader_signature_matches"] += 1
            if len(matches) < 2:
                matches.append((name, rva, raw, hit))
            pos = hit+1
    if out["reader_signature_matches"] != 1:
        if matches:
            out["status"] = "reader_ambiguous"
        return out
    name, rva, raw, hit = matches[0]
    if name != b".text":
        out["status"] = "reader_outside_text"
        return out
    out["reader_rva"] = rva+hit-raw
    # Upstream inspects the preceding 48 bytes. Refuse more than one
    # possible load rather than choosing the first backwards byte match.
    loads = []
    for pos in range(max(raw, hit-48), hit-6):
        if data[pos:pos+3] == LOAD:
            loads.append(pos)
    out["pointer_load_candidates"] = len(loads)
    if len(loads) != 1:
        out["status"] = "pointer_load_missing" if not loads else "pointer_load_ambiguous"
        return out
    pos = loads[0]
    load_rva = rva+pos-raw
    displacement, = struct.unpack_from("<i", data, pos+3)
    slot = load_rva+7+displacement
    out["pointer_load_rva"] = load_rva
    # The slot is a global pointer, not the settings object. It may be
    # zero-initialized (virtual-only storage). Never dereference offline.
    if slot < 0 or slot % 8 or not any(
        attrs & READ and attrs & WRITE and not attrs & EXECUTE
        and va <= slot and slot+8 <= va+virtual
        for _, va, virtual, _, _, attrs in table
    ):
        out["status"] = "pointer_slot_not_writable_data"
        return out
    out["settings_pointer_slot_rva"] = slot
    out["status"] = "static_candidate_known_build" if out["known_build_sha256_matches"] else "static_candidate_unrecognized_build"
    return out


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("fc64", type=Path, help="Local, original FC64.dll (read only)")
    args = p.parse_args()
    try:
        if args.fc64.name.casefold() != "fc64.dll":
            raise ValueError("expected FC64.dll")
        with args.fc64.open("rb") as file:
            result = locate(file.read(MAX_FILE+1))
    except (OSError, ValueError, struct.error) as exc:
        p.error(str(exc))
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
