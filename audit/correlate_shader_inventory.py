"""Offline correlation of existing diagnostic CSVs with locally owned archives/DLLs.

Only hashes and reflection metadata leave this program. No game execution,
bytecode export, inference of shader use, or rendering activation.
"""
import argparse
import collections
import csv
import json
import pathlib
import re
import runpy

HERE = pathlib.Path(__file__).resolve().parent
DIGEST = re.compile(r"[0-9a-f]{64}")
MAX_ROWS = 4096

def read_inventory(path):
    if path.stat().st_size > 400000:
        raise ValueError("inventory too large")
    records = {}
    total = 0
    with path.open(encoding="ascii", newline="") as f:
        reader = csv.DictReader(f)
        if reader.fieldnames != ["sha256", "match", "bytes"]:
            raise ValueError("unexpected inventory columns")
        for row in reader:
            total += 1
            if total > MAX_ROWS or None in row or any(v is None for v in row.values()):
                raise ValueError("invalid inventory row")
            sha = row["sha256"]
            match, size = int(row["match"]), int(row["bytes"])
            if not DIGEST.fullmatch(sha) or match not in (0, 1, 2) or not 32 <= size <= 16*1024*1024:
                raise ValueError("invalid shader record")
            if sha in records:
                if records[sha]["bytes"] != size or records[sha]["match"] != match:
                    raise ValueError("conflicting duplicate")
                records[sha]["creations"] += 1
            else:
                records[sha] = {"bytes": size, "match": match, "creations": 1}
    return records

def correlate(records, sources, txaa):
    """sources: iterable of (source name, iterable of parsed shader metadata)."""
    matches = collections.defaultdict(list)
    source_counts = {}
    for source, shaders in sources:
        if source in source_counts:
            raise ValueError("duplicate source name")
        found = set()
        for shader in shaders:
            sha = shader["sha256"]
            if sha not in records:
                continue
            if shader["size"] != records[sha]["bytes"] or shader["stage"] != "pixel":
                raise ValueError("inconsistent static shader metadata")
            found.add(sha)
            matches[sha].append({"source": source, "key": shader.get("key"),
                                 "bindings": shader["bindings"]})
        source_counts[source] = len(found)
    txaa_modes = sorted(v["mode"] for v in txaa["shader_variants"]
                        if v["dxbc"]["sha256"] in records)
    shortlist = []
    for sha in sorted(matches):
        for entry in matches[sha]:
            names = {b["name"] for b in entry["bindings"]}
            roles = []
            if names & {"MotionVectorsTexture","MotionVectorsTexture_TextureObject",
                        "MotionVectorTexture","MotionVectorSampler"}:
                roles.append("motion_input")
            if names & {"SceneColorTexture","OriginalSceneTexture","ColorSampler"}:
                roles.append("scene_input")
            if names & {"DepthTexture","DepthTexture_TextureObject","LinearDepthTexture",
                        "LinearDepthTexture__TexObj__","HalfLinearDepthTexture"}:
                roles.append("depth_input")
            if "CTemporalEffectsProvider" in names:
                roles.append("temporal_constants")
            if roles:
                shortlist.append({"sha256":sha,"source":entry["source"],"key":entry["key"],
                                  "roles":roles,"bindings":entry["bindings"],
                                  "runtime_usage_verified":False})
    return {"schema":1,"unique_created":len(records),
            "creation_records":sum(r["creations"] for r in records.values()),
            "source_matches":source_counts,"unique_identified":len(matches),
            "unknown":sorted(set(records)-set(matches)),
            "txaa_modes_created":txaa_modes,"shortlist":shortlist,
            "runtime_usage_verified":False,"activation_allowed":False}

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("inventory", type=pathlib.Path)
    p.add_argument("--archive", type=pathlib.Path, action="append", default=[])
    p.add_argument("--dll", type=pathlib.Path, action="append", default=[])
    p.add_argument("--previous", type=pathlib.Path)
    args = p.parse_args()
    records = read_inventory(args.inventory)
    sources = []
    if args.archive:
        scan = runpy.run_path(str(HERE/"scan_patch.py"))["scan"]
        for path in args.archive:
            result = scan(path)
            if result["errors"] or result["stats"].get("skipped_size",0):
                raise ValueError("incomplete archive scan")
            sources.append((path.name,[dict(s,key=x["key"]) for x in result["shader_resources"] for s in x["shaders"]]))
    inspect = runpy.run_path(str(HERE/"fc4_shader_inspect.py"))["inspect"]
    for path in args.dll:
        if path.stat().st_size > 128*1024*1024:
            raise ValueError("DLL too large")
        sources.append((path.name,inspect(path.read_bytes())))
    result = correlate(records,sources,json.loads((HERE/"txaa-modes.json").read_text()))
    if args.previous:
        previous = read_inventory(args.previous)
        result["comparison"] = {"common":len(set(previous)&set(records)),
                                "new":len(set(records)-set(previous)),
                                "previous_only":len(set(previous)-set(records))}
    print(json.dumps(result,indent=2))

if __name__ == "__main__":
    main()
