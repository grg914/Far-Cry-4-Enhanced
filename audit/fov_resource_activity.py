"""Correlate an existing FC4Hook File Activity log with the pinned FOV targets.

Offline only: no hooks, game calls, archive reads, installation or activation.
A path request is not resource creation; neither proves winning archive bytes
or active camera consumption. The input is an untrusted third-party log.
"""
import argparse
import hashlib
import json
import pathlib
import re
import runpy
from viewmodel_payload_probe import ROOT, view

MAX_BYTES = 32 * 1024 * 1024
MAX_ROWS = 250000
HEADER = b"# FC4Hook file log:"
ROW = re.compile(rb"([0-9a-fA-F]{16})  (.+)")
TYPE = re.compile(rb"\[([A-Za-z_][A-Za-z0-9_]{0,94}|\?)\] (.+)")
PACKAGE_EVENTS = {b"PackageUse", b"PackageAdd", b"PackageRemove"}

def target_groups():
    vehicle = runpy.run_path(str(ROOT / "native-builder/vehicle_fov.py"))
    groups = {"viewmodel": set(view.pinned_targets(95)),
              "vehicle": set(vehicle["KEYS"]["vehicle"]),
              "mount": set(vehicle["KEYS"]["mount"])}
    if [len(groups[k]) for k in groups] != [240,95,10] or len(set.union(*groups.values())) != 345:
        raise ValueError("FOV target coverage mismatch")
    return groups

def analyze(raw):
    if not raw or len(raw) > MAX_BYTES:
        raise ValueError("File Activity log empty or too large")
    lines = raw.splitlines()
    if len(lines) > MAX_ROWS or not lines[0].startswith(HEADER):
        raise ValueError("Invalid File Activity log header or row count")
    groups = target_groups()
    owner = {key: group for group, keys in groups.items() for key in keys}
    hits = {}
    counts = {"path_request":0,"resource_create":0,"package_event":0}
    headers = 0
    for line in lines:
        if line.startswith(HEADER):
            headers += 1
            continue
        if not line:
            continue
        if len(line) > 1024 or b"\x00" in line:
            raise ValueError("Invalid File Activity row length or NUL")
        match = ROW.fullmatch(line)
        if not match:
            raise ValueError("Invalid File Activity row")
        key = match[1].decode("ascii").lower()
        body = match[2]
        typed = TYPE.fullmatch(body)
        if body.startswith(b"[") and not typed:
            raise ValueError("Unrecognized typed File Activity row")
        if typed and typed[1] in PACKAGE_EVENTS:
            kind = "package_event"
        elif typed:
            kind = "resource_create"
        else:
            kind = "path_request"
        counts[kind] += 1
        if key not in owner:
            continue
        hit = hits.setdefault(key, {"path_request":False,"resource_create":False,
                                     "package_event":False,"loose_mod_annotation":False,
                                     "reported_types":set()})
        hit[kind] = True
        if kind == "resource_create":
            hit["reported_types"].add(typed[1].decode("ascii"))
        if kind != "package_event" and b"   <- " in body:
            hit["loose_mod_annotation"] = True
    if not sum(counts.values()):
        raise ValueError("No observed File Activity rows")
    result = {}
    for group, keys in groups.items():
        matched = sorted(keys & hits.keys())
        result[group] = {
            "targets":len(keys),
            "unique_observed_ids":len(matched),
            "path_requested":sum(hits[k]["path_request"] for k in matched),
            "resource_created":sum(hits[k]["resource_create"] for k in matched),
            "package_event":sum(hits[k]["package_event"] for k in matched),
            "loose_mod_annotated":sum(hits[k]["loose_mod_annotation"] for k in matched),
            "matches":[{"id":k, **{name:(sorted(value) if isinstance(value,set) else value)
                                         for name,value in hits[k].items()}} for k in matched]
        }
    return {"schema":1,"scope":"Existing third-party log; direct FAT key correlation only",
            "source_sha256":hashlib.sha256(raw).hexdigest(),"source_bytes":len(raw),
            "header_count":headers,"row_counts":counts,"groups":result,
            "same_session_verified":False,"log_completeness_verified":False,
            "exact_game_build_verified":False,"winning_archive_verified":False,
            "effective_camera_verified":False,"activation_allowed":False}

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("log",type=pathlib.Path)
    p.add_argument("--output",required=True,type=pathlib.Path)
    a = p.parse_args()
    try:
        if a.log.resolve()==a.output.resolve() or a.output.exists():
            raise ValueError("Output must be a new file")
        with a.log.open("rb") as f:
            result = analyze(f.read(MAX_BYTES+1))
        with a.output.open("x",encoding="utf-8") as f:
            json.dump(result,f,indent=2);f.write("\n")
    except (OSError,ValueError) as e:
        p.error(str(e))
    for name,group in result["groups"].items():
        print(f"{name}: {group['unique_observed_ids']}/{group['targets']} IDs observed; {group['resource_created']} creation records")
    print("Archive precedence and camera effect remain unverified.")

if __name__ == "__main__":
    main()
