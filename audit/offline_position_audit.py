"""Analyze the exact previously archived camera shader without game or GPU.

Private original assembly stays local; stdout contains only derived metadata.
The archived shader digest is reported provenance, not independently rehashed
DXBC. Static dependencies cannot establish the actual runtime raster projection.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import zipfile

TARGET = "79df77a96ab80b1af5b9df89c96079a8047dea9b46cc7dd6e30848f255396586"
BLOCKING_VERTICES = {
    "1f0fbec36bb359d59c67f0cbfe4c36889dbaec4fc47d4d64da214cf030815d27": "rejected_vertex_1",
    "3f49c39d252c2ce56947d3644c59bb2f38905466753c51776deec07ba0902c3a": "rejected_vertex_5",
    "e843e8366e02bd75610eeacee9ef1f136ba272e52b4aaea71e4ccbe8347c1889": "rejected_vertex_6",
    "e7104e529ebf63b1de85dec9ea16b482094f763592097aed4072078c212d091b": "rejected_vertex_7",
}
TREE_DOMAINS = {
    "15eb48286ce4c332ed6c18de2db7db9e33e294074b2891c0effa749f83e18027": "tree_domain_a1",
    "89e1f93f6b5adb7abc61a311976f9e6efdfa6acf99914902a4f3c23167aecd0c": "tree_domain_a2",
    "566407b9e9aafe6e121fa964cd0a30940a1e3bf4d04ffa898ee0724e3457753a": "tree_domain_b1",
    "9f69650b24a415f33a001545e98654fdf22d11cee1700ed78f48439c0b7bac5f": "tree_domain_b2",
    "d13dc756078d4cda375718e985402cedbcb12913bf691c57447e173922d62426": "tree_domain_b3",
}
MAX_REPORT = 16 * 1024 * 1024
MAX_ASSEMBLY = 1024 * 1024


def read_report(path):
    with path.open("rb") as f:
        data = f.read(MAX_REPORT + 1)
    if len(data) > MAX_REPORT:
        raise ValueError("report size limit")
    digest = hashlib.sha256(data).hexdigest()
    if path.suffix.lower() != ".zip":
        return json.loads(data), digest
    import io
    candidates = []
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        entries = [i for i in z.infolist() if not i.is_dir()]
        if len(entries) > 32 or sum(i.file_size for i in entries) > MAX_REPORT:
            raise ValueError("archive limits")
        for i in entries:
            if not i.filename.lower().endswith(".json"):
                continue
            with z.open(i) as f:
                raw = f.read(MAX_REPORT + 1)
            if len(raw) > MAX_REPORT:
                raise ValueError("member size limit")
            obj = json.loads(raw)
            if isinstance(obj, dict) and obj.get("scope") == "private_exact_temporal_disassembly":
                candidates.append(obj)
    if len(candidates) != 1:
        raise ValueError("expected exactly one private exact temporal report")
    return candidates[0], digest


def select_camera(report, target=TARGET, role="camera", *, stage="vertex"):
    if (not isinstance(report, dict) or report.get("schema") != 1
            or report.get("scope") != "private_exact_temporal_disassembly"
            or report.get("private_original_disassembly") is not True
            or not isinstance(report.get("matches"), list)):
        raise ValueError("unexpected private report format")
    matches = [m for m in report["matches"] if isinstance(m, dict)
               and m.get("sha256") == target]
    if len(matches) != 1:
        raise ValueError("exact camera identity missing or ambiguous")
    m = matches[0]
    if m.get("role") != role or m.get("stage") != stage or m.get("status") != "ready":
        raise ValueError("camera role/stage/status mismatch")
    a = m.get("assembly")
    if not isinstance(a, str):
        raise ValueError("missing assembly")
    raw = a.encode("utf-8")
    if not 0 < len(raw) <= MAX_ASSEMBLY or b"\0" in raw:
        raise ValueError("assembly limits")
    return raw


def validate_result(result, *, stage="vertex"):
    if not isinstance(result, dict) or set(result) != {"available", "failure", "header_class", "cb0_rows"}:
        raise ValueError("invalid analyzer schema")
    a, f, h, rows = (result[k] for k in ("available", "failure", "header_class", "cb0_rows"))
    if (type(a) is not bool or type(f) is not int or not 0 <= f <= 11
            or type(h) is not int or not 0 <= h <= 4 or not isinstance(rows, list)
            or any(type(i) is not int or not 0 <= i < 58 for i in rows)
            or rows != sorted(set(rows)) or a != (f == 0)
            or (not a and rows) or (a and h not in ((4,) if stage == "domain" else (1, 2, 3)))):
        raise ValueError("inconsistent analyzer metadata")
    return result


def analyze(report, digest, analyzer, target=TARGET, role="camera", *, details=False, stage="vertex"):
    if stage not in ("vertex", "domain") or (stage == "domain" and not details):
        raise ValueError("unsupported replay stage")
    raw = select_camera(report, target, role, stage=stage)
    command = [str(Path(analyzer).resolve())]
    if details:
        command.append("--domain-details" if stage == "domain" else "--vertex-details")
    run = subprocess.run(command, input=raw,
                         stdout=subprocess.PIPE, stderr=subprocess.DEVNULL,
                         timeout=20, check=True)
    if len(run.stdout) > 4096:
        raise ValueError("analyzer output limit")
    result = json.loads(run.stdout)
    if details:
        if not isinstance(result, dict):
            raise ValueError("invalid detail metadata")
        offset = result.pop("failure_byte_offset", None)
        other = result.pop("other_output_rows", None)
        if (type(offset) is not int or not 0 <= offset < len(raw)
                or not isinstance(other, list) or any(type(i) is not int or not 0 <= i < 58 for i in other)
                or other != sorted(set(other))):
            raise ValueError("invalid detail metadata")
        reported_invariant = result.pop("other_outputs_invariant", None) if stage == "domain" else None
        result = validate_result(result, stage=stage)
        if (result["available"] and offset) or (not result["available"] and other):
            raise ValueError("inconsistent detail metadata")
        changed = {44,45,53} if stage == "domain" else {44,45,46,47,53}
        invariant = result["available"] and not set(other).intersection(changed)
        if stage == "domain" and (type(reported_invariant) is not bool or reported_invariant != invariant):
            raise ValueError("inconsistent domain output dependency verdict")
        result = {**result, "failure_byte_offset": offset,
                  "failure_line": raw[:offset].count(b"\n")+1 if not result["available"] and offset else None,
                  "other_output_rows": other,
                  "other_outputs_invariant": invariant}
    else:
        result = validate_result(result)
    return {"schema": 1, "scope": "archived_static_position_dependency_only",
            "source_report_sha256": digest, "shader_sha256_reported": target,
            "assembly_sha256": hashlib.sha256(raw).hexdigest(),
            "position_dependencies": result,
            "current_projection_rows_all_observed": result["available"] and
            all(i in result["cb0_rows"] for i in range(44, 48)),
            "actual_raster_projection_verified": False, "live_jitter_verified": False,
            "activation_allowed": False}


def analyze_blocking(report, digest, analyzer):
    # Verify every expected original before executing any analyzer.
    for sha, role in BLOCKING_VERTICES.items():
        select_camera(report, sha, role)
    results = [analyze(report, digest, analyzer, sha, role, details=True)
               for sha, role in BLOCKING_VERTICES.items()]
    return {"schema": 1, "scope": "blocking_vertex_static_replay",
            "source_report_sha256": digest, "matches": results,
            "all_projection_rows_observed": all(r["current_projection_rows_all_observed"] for r in results),
            "actual_raster_projection_verified": False, "activation_allowed": False}


def analyze_tree_domains(report, digest, analyzer):
    for sha, role in TREE_DOMAINS.items():
        select_camera(report, sha, role, stage="domain")
    results = [analyze(report, digest, analyzer, sha, role, details=True, stage="domain")
               for sha, role in TREE_DOMAINS.items()]
    return {"schema": 1, "scope": "tree_domain_static_replay",
            "source_report_sha256": digest, "matches": results,
            "all_projection_rows_observed": all(r["current_projection_rows_all_observed"] for r in results),
            "all_other_outputs_invariant": all(r["position_dependencies"]["other_outputs_invariant"] for r in results),
            "all_position_policies_satisfied": all(r["current_projection_rows_all_observed"] and
                r["position_dependencies"]["other_outputs_invariant"] and
                set(r["position_dependencies"]["cb0_rows"]) <= {6,8,44,45,46,47}
                for r in results),
            "actual_raster_projection_verified": False, "activation_allowed": False}


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("report", type=Path)
    p.add_argument("--analyzer", required=True, type=Path)
    mode = p.add_mutually_exclusive_group()
    mode.add_argument("--blocking-vertices", action="store_true", help="Replay the four exact archived projecting vegetation VS")
    mode.add_argument("--tree-domains", action="store_true", help="Replay the five exact archived projecting tree DS")
    args = p.parse_args()
    try:
        report, digest = read_report(args.report)
        run = analyze_tree_domains if args.tree_domains else analyze_blocking if args.blocking_vertices else analyze
        print(json.dumps(run(report, digest, args.analyzer), indent=2))
    except (OSError, ValueError, RuntimeError, zipfile.BadZipFile, subprocess.SubprocessError) as exc:
        # Never echo private assembly or arbitrary exception text.
        print("offline position audit failed: " + type(exc).__name__, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
