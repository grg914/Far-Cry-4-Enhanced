"""Classify a FC4Hook Developer > Dump natives export, without calling the game."""
import argparse
import json
from pathlib import Path
import re

MAX_BYTES = 2 * 1024 * 1024
MAX_ROWS = 30000
NAME = re.compile(r"[CL?] [A-Za-z_][A-Za-z0-9_]*(?:\.[A-Za-z_][A-Za-z0-9_]*){0,2}")
KNOWN = ("CAPI_Player.SetPlayerFOV", "CAPI_Player.SetPlayerNearFOV",
         "CAPI_Player.GetPlayerFOV", "SetHudVisible")
# Terms are leads, not capability definitions; keep source names intact.
PATTERNS = {
    "resolution_viewport": re.compile(r"resolution|viewport|renderscale|render_scale|subresolution|backbuffer|screen(size|width|height)|displaymode", re.I),
    "camera_projection": re.compile(r"camera|projection|pinhole|jitter|fieldofview|fov|viewmatrix|viewangle", re.I),
    "temporal_resources": re.compile(r"motionvector|velocitybuffer|depthbuffer|scenecolor|temporal|antialias|upscal|dlss", re.I),
    "aim_input": re.compile(r"sensitiv|ironsight|aimdown|aiming|zoom|mouse|lookinput|look_input|lookscale|look_scale|inputaxis", re.I),
    "native_menu_receiver": re.compile(r"scaleform|gfx|flash|movie|dataprovider|dataoptions|pagechange|register.*(menu|ui)|menu|fscommand", re.I),
    "hud_composition": re.compile(r"hud|overlay|uiscale|screenui", re.I),
}
def analyze(raw):
    if len(raw) > MAX_BYTES:
        raise ValueError("native dump exceeds size limit")
    rows = {}
    lines = raw.decode("utf-8-sig").splitlines()
    if not lines or len(lines) > MAX_ROWS:
        raise ValueError("invalid native dump row count")
    ignored = 0
    for line in lines:
        if not NAME.fullmatch(line):
            # Upstream can traverse arbitrary keys, including nonidentifier
            # names. Never interpret those as callable dotted identifiers.
            if re.fullmatch(r"[CL?] [^\x00-\x1f\x7f]{1,512}", line):
                ignored += 1
                continue
            raise ValueError("invalid native dump line")
        kind, name = line.split(" ", 1)
        if name in rows and rows[name] != kind:
            raise ValueError("conflicting native kinds for " + name)
        rows[name] = kind
    if not rows:
        raise ValueError("no callable identifier names")
    counts = {k: sum(v == k for v in rows.values()) for k in ("C", "L", "?")}
    groups = {}
    for label, pattern in PATTERNS.items():
        groups[label] = [{"name": name, "kind": kind}
                         for name, kind in sorted(rows.items()) if pattern.search(name)]
    return {"schema": 1, "unique_names": len(rows), "kind_counts": counts,
            "nonidentifier_rows_ignored": ignored,
            "known_source_functions": {name: rows.get(name) for name in KNOWN},
            "candidate_groups": groups, "signatures_verified": False,
            "internal_resolution_control_verified": False,
            "same_render_frame_verified": False, "activation_allowed": False}

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("dump", type=Path)
    args = p.parse_args()
    try:
        if args.dump.stat().st_size > MAX_BYTES:
            raise ValueError("native dump exceeds size limit")
        with args.dump.open("rb") as f:
            result = analyze(f.read(MAX_BYTES+1))
    except (OSError, ValueError) as e:
        p.error(str(e))
    print(json.dumps(result, indent=2, ensure_ascii=False))

if __name__ == "__main__":
    main()
