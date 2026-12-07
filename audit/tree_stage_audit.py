"""Private static tree-stage candidate search. No game launch or shader export.

Reads local owned shader archive and compares exact DXBC stage signatures.
Structural compatibility is a lead, never runtime binding or activation proof.
"""
import argparse
import hashlib
import json
import struct
from pathlib import Path
from camera_shader_audit import archive_resources, inspector, unpack, name

TARGETS = {
    "6e89ae8344e69d72b06031d69406cfaa6051d1af9676996c4cb8d05e270edef2",
    "3e1c8132e3f4079b21f309bf419f6ededa906d3e495c5fdd26d1997f5f6b957b",
    "82ff90fa0d9fda3e568fef232fc5c9183df4211c322f546aee30cb4d0c76df3d",
}
SIGNATURE_TAGS = {
    b"ISGN": ("input", 24, 0), b"OSGN": ("output", 24, 0),
    b"PCSG": ("patch", 24, 0), b"OSG5": ("output", 28, 4),
    b"ISG1": ("input", 32, 4), b"OSG1": ("output", 32, 4),
    b"PSG1": ("patch", 32, 4),
}
MAX_STAGES = 100000
MAX_LEADS = 128
MAX_COMPARISONS = 2000000


def signatures(blob):
    """Recognize legacy and stream/min-precision signature records.
    Return immutable (semantic, index, register, component type, sys, mask).
    Refuse malformed or multistream signatures rather than guessing layout.
    """
    if len(blob) < 32 or blob[:4] != b"DXBC":
        raise ValueError("not DXBC")
    size, count = unpack("<2I", blob, 24)
    if size != len(blob) or not 1 <= count <= 64 or 32+4*count > size:
        raise ValueError("container bounds")
    result = {}
    for i in range(count):
        off, = unpack("<I", blob, 32+4*i)
        if off < 32+4*count or off+8 > size:
            raise ValueError("chunk bounds")
        tag = blob[off:off+4]
        n, = unpack("<I", blob, off+4)
        if n > size-off-8:
            raise ValueError("chunk size")
        if tag not in SIGNATURE_TAGS:
            continue
        role, stride, prefix = SIGNATURE_TAGS[tag]
        if role in result:
            raise ValueError("ambiguous signature")
        data = blob[off+8:off+8+n]
        entries, table = unpack("<2I", data, 0)
        if entries > 128 or table < 8 or table+entries*stride > n:
            raise ValueError("signature bounds")
        rows = []
        occupied = {}
        semantics = set()
        for j in range(entries):
            pos = table+j*stride
            if prefix and unpack("<I", data, pos)[0]:
                raise ValueError("nonzero stream")
            no, idx, sys, typ, reg, flags = unpack("<6I", data, pos+prefix)
            semantic = name(data, no).lower()
            mask = flags & 255
            if no < table+entries*stride or not semantic or not 0 < mask <= 15 or typ not in (1, 2, 3):
                raise ValueError("signature parameter")
            if (semantic, idx) in semantics or occupied.get(reg, 0)&mask:
                raise ValueError("overlapping signature")
            semantics.add((semantic, idx))
            occupied[reg] = occupied.get(reg, 0)|mask
            rows.append((semantic, idx, reg, typ, sys, mask))
        result[role] = tuple(rows)
    return result


def compatible(producer, consumer):
    # Exact normal interstage linkage: name, index, register, type, system
    # value and mask inclusion. Never infer missing inputs.
    return bool(producer and consumer) and all(
        any(out[:5] == inp[:5] and out[5]&inp[5] == inp[5] for out in producer)
        for inp in consumer)


def projects(sig):
    return sum(row[4] == 1 and row[5] == 15 and row[3] == 3
               for row in sig.get("output", ())) == 1


def audit(resources, targets=TARGETS):
    seen = set()
    stages = {k: [] for k in ("geometry", "hull", "domain")}
    vertices = {}
    rejected = 0
    scanned = 0
    for key, data in resources:
        scanned += 1
        for sh in inspector.inspect(data):
            sha, stage = sh["sha256"], sh["stage"]
            if sha not in targets and stage not in stages:
                continue
            if sha in seen:
                continue
            if len(seen) >= MAX_STAGES:
                raise ValueError("stage inventory limit")
            seen.add(sha)
            off = int(sh["file_offset"], 16)
            blob = data[off:off+sh["size"]]
            if hashlib.sha256(blob).hexdigest() != sha:
                raise ValueError("shader identity mismatch")
            try:
                sig = signatures(blob)
            except ValueError:
                rejected += 1
                continue
            entry = {"sha256": sha, "resource": key, "sig": sig,
                     "projects": projects(sig)}
            if sha in targets:
                if stage != "vertex":
                    raise ValueError("target stage mismatch")
                if not sig.get("output") or entry["projects"]:
                    raise ValueError("expected nonprojecting target")
                vertices[sha] = entry
            else:
                stages[stage].append(entry)
    comparisons = 0
    def matches(p, c):
        nonlocal comparisons
        comparisons += 1
        if comparisons > MAX_COMPARISONS:
            raise ValueError("link comparison budget")
        return compatible(p,c)

    def lead(v, stage):
        return {"sha256": v["sha256"], "resource": v["resource"],
                "stage": stage, "declares_position": v["projects"]}

    rows = []
    for sha, vertex in sorted(vertices.items()):
        leads = []
        output = vertex["sig"]["output"]
        for gs in stages["geometry"]:
            if matches(output, gs["sig"].get("input")):
                leads.append([lead(gs, "geometry")])
        for hs in stages["hull"]:
            if not matches(output, hs["sig"].get("input")):
                continue
            linked = False
            for ds in stages["domain"]:
                if not matches(hs["sig"].get("output"), ds["sig"].get("input")) or not matches(
                        hs["sig"].get("patch"), ds["sig"].get("patch")):
                    continue
                linked = True
                pair = [lead(hs, "hull"), lead(ds, "domain")]
                leads.append(pair)
                if not ds["projects"]:
                    for gs in stages["geometry"]:
                        if matches(ds["sig"].get("output"), gs["sig"].get("input")):
                            leads.append(pair+[lead(gs, "geometry")])
                if len(leads)>MAX_LEADS:
                    raise ValueError("candidate chain limit")
            if not linked:
                leads.append([lead(hs, "hull")])
            if len(leads)>MAX_LEADS:
                raise ValueError("candidate chain limit")
        if len(leads)>MAX_LEADS:
            raise ValueError("candidate chain limit")
        leads.sort(key=lambda chain: tuple(x["sha256"] for x in chain))
        rows.append({"vertex_sha256": sha, "candidate_chains": leads})
    return {"schema": 1, "scope": "tree_static_stage_link_candidates",
            "resources_scanned": scanned, "stage_counts": {k:len(v) for k,v in stages.items()},
            "signature_rejected": rejected, "comparisons": comparisons,
            "unmatched_vertices": sorted(set(targets)-set(vertices)), "matches": rows,
            "runtime_binding_verified": False, "activation_allowed": False}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--fat", type=Path, required=True)
    args = p.parse_args()
    try:
        print(json.dumps(audit(archive_resources(args.fat)), indent=2))
    except (ValueError, OSError, struct.error) as exc:
        p.error(str(exc))


if __name__ == "__main__":
    main()
