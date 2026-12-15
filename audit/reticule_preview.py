"""Offline FEU8 instance preview. Never changes an archive or installs a movie."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct

from feu_menu_sources import (MAX_ENTRIES, MAX_MOVIE, fat_rows, inspect_movie,
                              name_key, system_lzo)

TARGET = r"ui\singleplayer\hud\mainhud\h_reticule.feu"
KEY = name_key(TARGET)
# Hypotheses only. Do not infer directions from texture indices or draw order.
BAR = re.compile(rb"(reticule|reticle|crosshair)(?:_?(?:bar|line))?_?(left|right|up|down|top|bottom)", re.I)
DIRECTIONS = {b"top": b"up", b"bottom": b"down"}
# CXFORMWITHALPHA: no add, multiply, ten signed bits each, identity RGB, alpha zero.
ALPHA_ZERO = int("01" + "1010" + "0100000000"*3 + "0000000000" + "00", 2).to_bytes(6, "big")


def sources(root):
    """Read every matching variant without assuming archive priority."""
    for archive in ("common", "patch", "patch_chn"):
        fat, dat = (root / (archive + suffix) for suffix in (".fat", ".dat"))
        if not fat.exists() and not dat.exists():
            continue
        if fat.stat().st_size > 32 + 20 * MAX_ENTRIES:
            raise ValueError("oversized FAT")
        rows = fat_rows(fat.read_bytes(), dat.stat().st_size, {KEY})
        if KEY not in rows:
            continue
        offset, length, flags = rows[KEY]
        with dat.open("rb") as stream:
            stream.seek(offset)
            raw = stream.read(length)
        if len(raw) != length:
            raise ValueError("short DAT read")
        yield archive, system_lzo()(raw, flags >> 2) if flags & 3 else raw


def skip_matrix(data):
    bit = 40  # flags, depth, character
    def take(n):
        nonlocal bit
        if bit + n > len(data)*8:
            raise ValueError("short MATRIX")
        value = 0
        for _ in range(n):
            value = value*2 + ((data[bit//8] >> (7-bit%8)) & 1)
            bit += 1
        return value
    for _ in range(2):
        if take(1):
            take(2 * take(5))
    take(2 * take(5))
    return (bit+7)//8


def tag(code, body):
    n = len(body)
    return (struct.pack("<H", code*64 + min(n, 63)) +
            (struct.pack("<I", n) if n >= 63 else b"") + body)


def read_selection(path):
    """An explicit, private, source-pinned selection, never an install recipe."""
    with path.open("rb") as f:
        data = f.read(8193)
    if not data or len(data) > 8192:
        raise ValueError("selection size")
    def unique(pairs):
        result = {}
        for key, value in pairs:
            if key in result:
                raise ValueError("duplicate selection key")
            result[key] = value
        return result
    return validate_selection(json.loads(data, object_pairs_hook=unique))


def validate_selection(selection):
    if not isinstance(selection, dict) or set(selection) != {"source_sha256", "sprite", "instances"}:
        raise ValueError("selection fields")
    digest, sprite, instances = (selection[k] for k in ("source_sha256", "sprite", "instances"))
    if not isinstance(digest, str) or not re.fullmatch("[0-9a-f]{64}", digest):
        raise ValueError("selection digest")
    if sprite is not None and (type(sprite) is not int or not 1 <= sprite <= 65535):
        raise ValueError("selection sprite")
    if not isinstance(instances, list) or len(instances) != 4:
        raise ValueError("expected four explicit instances")
    depths, names = set(), set()
    for row in instances:
        if not isinstance(row, dict) or set(row) != {"depth", "character", "name"}:
            raise ValueError("selection instance fields")
        depth, char, name = (row[k] for k in ("depth", "character", "name"))
        if any(type(v) is not int or not 1 <= v <= 65535 for v in (depth, char)):
            raise ValueError("selection placement identity")
        if not isinstance(name, str) or not re.fullmatch(r"[\x21-\x7e]{1,128}", name):
            raise ValueError("selection name")
        if depth in depths or name in names:
            raise ValueError("duplicate selection instance")
        depths.add(depth)
        names.add(name)
    return selection


def preview(raw, selection=None, inventory=False):
    # Validate the complete tag tree before reading any lengths or recursing.
    _, movie_info = inspect_movie(raw)
    source_hash = hashlib.sha256(raw).hexdigest()
    if selection is not None:
        validate_selection(selection)
        if selection["source_sha256"] != source_hash:
            raise ValueError("selection source mismatch")
    header = 12 + (5 + 4*(raw[8] >> 3) + 7)//8
    sets = []
    hits = 0
    timelines = []
    owners = set()
    duplicate_owner = False
    inventory_count = 0
    def timeline(data, owner, declared_frames):
        nonlocal hits, duplicate_owner, inventory_count
        if owner in owners:
            duplicate_owner = True
        owners.add(owner)
        pos = 0
        chunks, changes, depths = [], {}, set()
        supported = declared_frames == 1
        names = set()
        frames = 0
        placements = []
        blockers = set()
        action_tags = 0
        while pos < len(data):
            start = pos
            word, = struct.unpack_from("<H", data, pos)
            pos += 2
            code, size = divmod(word, 64)
            if size == 63:
                size, = struct.unpack_from("<I", data, pos)
                pos += 4
            body = data[pos:pos+size]
            pos += size
            chunks.append(data[start:pos])
            if code == 39:
                child, count = struct.unpack_from("<HH", body)
                if not child:
                    raise ValueError("invalid sprite id")
                nested = timeline(body[4:], child, count)
                if nested != body[4:]:
                    chunks[-1] = tag(39, body[:4]+nested)
            elif code == 1:
                if size:
                    raise ValueError("invalid ShowFrame")
                frames += 1
            elif code in (12, 59, 82):
                action_tags += 1
            elif code in (4, 5, 28, 70, 94):
                supported = False  # other placement/removal semantics
                blockers.add("placement_or_removal_" + str(code))
            elif code == 26:
                if len(body) < 5 or body[0] not in (2, 6, 34, 38):
                    supported = False  # moves, masks, transforms or actions
                    blockers.add("unsupported_placeobject2")
                    continue
                depth, character = struct.unpack_from("<HH", body, 1)
                if not depth or not character or depth in depths:
                    supported = False
                    blockers.add("invalid_or_reused_depth")
                depths.add(depth)
                end = skip_matrix(body) if body[0] & 4 else 5
                if end > len(body):
                    raise ValueError("MATRIX outside placement")
                if not body[0] & 32:
                    if end != len(body):
                        supported = False
                    continue
                if not body.endswith(b"\0") or b"\0" in body[end:-1]:
                    raise ValueError("invalid placement name")
                literal = body[end:-1]
                name = literal.lower()
                if inventory and inventory_count < 4096:
                    placements.append({"depth": depth, "character": character,
                                       "name": literal.decode("ascii", errors="backslashreplace"),
                                       "ascii_selectable": bool(re.fullmatch(rb"[\x21-\x7e]{1,128}", literal)),
                                       "frame": frames+1})
                    inventory_count += 1
                elif inventory:
                    blockers.add("inventory_limit")
                if selection is not None:
                    if owner != selection["sprite"]:
                        continue
                    selected = next((r for r in selection["instances"] if r["depth"] == depth and
                                     r["character"] == character and r["name"].encode("ascii") == literal), None)
                    if selected is None:
                        continue
                    hits += 1
                    if depth in changes or frames:
                        supported = False
                    changes[depth] = (len(chunks)-1, depth, body, end)
                else:
                    m = BAR.fullmatch(name)
                    if not m:
                        continue
                    hits += 1
                    direction = DIRECTIONS.get(m[2], m[2])
                    names.add(name[:-len(m[2])])
                    if direction in changes or frames:
                        supported = False
                    changes[direction] = (len(chunks)-1, depth, body, end)
        if inventory and len(timelines) < 4096:
            timelines.append(dict(sprite=owner, declared_frames=declared_frames, observed_frames=frames,
                                  simple_single_frame=bool(supported and frames == 1),
                                  action_tags=action_tags, blockers=sorted(blockers),
                                  placements=placements))
        if supported and len(changes) == 4 and (selection is not None or len(names) == 1) and frames == 1:
            sets.append((owner, sorted(row[1] for row in changes.values())))
            for index, _, body, end in changes.values():
                chunks[index] = tag(26, bytes([body[0] | 8])+body[1:end]+ALPHA_ZERO+body[end:])
        return b"".join(chunks)

    tags = timeline(raw[header:], None, struct.unpack_from("<H", raw, header-2)[0])
    report = dict(key=KEY, source_sha256=source_hash,
                  matching_placements=hits, candidate_sets=len(sets),
                  selection_mode="exact" if selection is not None else "hypothesis",
                  duplicate_sprite_ids=duplicate_owner,
                  binding_verified=False, deployable=False)
    if inventory:
        report.update(timelines=timelines, inventory_may_be_truncated=inventory_count >= 4096 or len(timelines) >= 4096,
                      tag_counts=movie_info["tags"], imports=movie_info["imports"])
    if duplicate_owner or hits != 4 or len(sets) != 1:
        return report, None
    result = raw[:4] + struct.pack("<I", header+len(tags)) + raw[8:header] + tags
    inspect_movie(result)
    report.update(sprite=sets[0][0], depths=sets[0][1],
                  preview_sha256=hashlib.sha256(result).hexdigest())
    return report, result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group(required=True)
    source.add_argument("--data-dir", type=Path)
    source.add_argument("--movie", type=Path)
    parser.add_argument("--private-preview", type=Path, help="new directory, never an archive")
    parser.add_argument("--inventory", action="store_true", help="report literal named simple placements, even without a match")
    parser.add_argument("--selection", type=Path, help="private JSON: exact source_sha256, sprite and four depth/character/name triples")
    args = parser.parse_args()
    if args.selection and not args.movie:
        parser.error("explicit selection requires a single unpacked movie")
    if args.inventory and args.private_preview:
        parser.error("inventory is read-only; run preview separately")
    selection = read_selection(args.selection) if args.selection else None
    if args.movie:
        if args.movie.name.lower() != "h_reticule.feu" or args.movie.stat().st_size > MAX_MOVIE:
            parser.error("expected h_reticule.feu")
        movies = [("unpacked", args.movie.read_bytes())]
    else:
        movies = list(sources(args.data_dir))
    if not movies:
        parser.error("target absent")
    results = [(name, *preview(raw, selection=selection, inventory=args.inventory)) for name, raw in movies]
    print(json.dumps({name: report for name, report, _ in results}, indent=2))
    if args.private_preview and all(data for _, _, data in results):
        args.private_preview.mkdir(mode=0o700, exist_ok=False)
        for name, _, data in results:
            with (args.private_preview / (name + "_reticule.preview")).open("xb") as out:
                out.write(data)
    return 0 if args.inventory or all(data for _, _, data in results) else 2


if __name__ == "__main__":
    raise SystemExit(main())
