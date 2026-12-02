"""Inspect a bounded FC4 diagnostic report; no activation decision."""
import argparse
import json
import math
import re
import struct
from pathlib import Path

DIGEST = re.compile(r"[0-9a-f]{64}")
HEX = re.compile(r"[0-9a-f]{224}")

def target(value):
    if not isinstance(value, dict):
        raise ValueError("invalid target")
    fields = tuple(value.get(k) for k in ("width", "height", "samples", "format"))
    if any(type(x) is not int or not 0 <= x <= 0xffffffff for x in fields):
        raise ValueError("invalid descriptor")
    return fields

def analyze(report, audited):
    if report.get("schema") != 1 or report.get("diagnostic_only") is not True:
        raise ValueError("unsupported report")
    frames = report.get("frames")
    if not isinstance(frames, list) or len(frames) > 32:
        raise ValueError("invalid frame count")
    summary = []
    for frame in frames:
        sha = frame.get("sha256", "")
        if not DIGEST.fullmatch(sha) or frame.get("match") not in (1, 2):
            raise ValueError("invalid shader identification")
        inputs = frame.get("inputs")
        if not isinstance(inputs, list) or len(inputs) != 5:
            raise ValueError("invalid input list")
        motion, history, scene, previous, accumulation = map(target, inputs)
        output = target(frame.get("backbuffer"))
        target(frame.get("output"))
        target(frame.get("depth_attachment"))
        relevant = (motion, history, scene, previous, output)
        if not all(x[0] and x[1] and x[2] for x in relevant):
            geometry = "missing"
        elif any(x[2] != 1 for x in relevant):
            geometry = "multisampled"
        elif any(x[:2] != scene[:2] for x in (motion, history, previous)):
            geometry = "inconsistent"
        elif scene[:2] == output[:2]:
            geometry = "native_size"
        elif scene[0] < output[0] and scene[1] < output[1] and scene[0]*output[1] == scene[1]*output[0]:
            geometry = "smaller_candidate"
        else:
            geometry = "other"
        # Partial passes may reveal dimensions even without temporal history.
        # This is descriptor evidence only, not a complete frame or usable DLSS input.
        partial = (motion, scene, output)
        if not all(x[0] and x[1] and x[2] for x in partial):
            motion_scene = "missing"
        elif any(x[2] != 1 for x in partial):
            motion_scene = "multisampled"
        elif motion[:2] != scene[:2]:
            motion_scene = "inconsistent"
        elif scene[:2] == output[:2]:
            motion_scene = "native_size"
        elif scene[0] < output[0] and scene[1] < output[1] and scene[0]*output[1] == scene[1]*output[0]:
            motion_scene = "smaller_candidate"
        else:
            motion_scene = "other"
        summary.append({"sha256": sha, "audited_constant_layout": sha in audited,
                        "match": frame["match"], "scene": list(scene[:2]),
                        "backbuffer": list(output[:2]), "geometry": geometry,
                        "motion_scene_geometry": motion_scene})
    sample = report.get("constant_sample")
    decoded = None
    state = report.get("constant_state")
    if type(state) is not int or not 0 <= state <= 4 or (state == 3) != (sample is not None):
        raise ValueError("invalid capture state")
    if sample is not None:
        sha = sample.get("sha256", "")
        raw = sample.get("hex", "")
        if sha not in audited or not HEX.fullmatch(raw):
            raise ValueError("unknown layout or malformed sample")
        if not any(f["sha256"] == sha and f["match"] == 1 for f in summary):
            raise ValueError("sample not correlated with an exact match")
        values = struct.unpack("<28f", bytes.fromhex(raw))
        def safe(v):
            return v if math.isfinite(v) else None
        decoded = {"sha256": sha, "matrix_words": list(map(safe, values[:16])),
                   "jitter_words": list(map(safe, values[16:20])),
                   "scene_size_words": list(map(safe, values[20:24])),
                   "temporal_words": list(map(safe, values[24:28]))}
    return {"observations": len(summary), "frames": summary, "constant_words": decoded,
            "activation_allowed": False}

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("report", type=Path)
    args = p.parse_args()
    if args.report.stat().st_size > 65536:
        p.error("report too large")
    registry = json.loads(Path(__file__).with_name("temporal-constants.json").read_text(encoding="utf-8"))
    print(json.dumps(analyze(json.loads(args.report.read_text(encoding="utf-8")),
                            {e["sha256"] for e in registry}), indent=2, allow_nan=False))

if __name__ == "__main__":
    main()
