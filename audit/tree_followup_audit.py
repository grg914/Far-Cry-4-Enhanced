"""One local private follow-up for the exact archived FC4 tree chains.
No game launch, runtime DLL, SDK, original bytecode export or network upload.
The JSON contains original disassembly: keep it private, never commit it.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from camera_shader_audit import archive_resources, native_temporal_disassembly
from offline_position_audit import BLOCKING_VERTICES, analyze_blocking
from run_blocking_audit import build_analyzer

# The owner's 34925-resource audit found these exact compatible stages.
# These are static candidates only, not runtime-attested links.
TREE_STAGES = {
    "dc9e132af911da158f07091a2cd256d6a21cefa475ffc6a126b72ab4b6f81cde": ("tree_hull_a", "hull", "1c7ff42ffa58f5b2"),
    "91a66ea990c060461f1be52d3e69217803fdfa281faf27dcf95a6c5388df2fc4": ("tree_hull_b", "hull", "1c7ff42ffbe8f4f7"),
    "15eb48286ce4c332ed6c18de2db7db9e33e294074b2891c0effa749f83e18027": ("tree_domain_a1", "domain", "1c7fff6ffbe8f4f7"),
    "89e1f93f6b5adb7abc61a311976f9e6efdfa6acf99914902a4f3c23167aecd0c": ("tree_domain_a2", "domain", "1c7fff6ffe48f369"),
    "566407b9e9aafe6e121fa964cd0a30940a1e3bf4d04ffa898ee0724e3457753a": ("tree_domain_b1", "domain", "1c7fff6ffd28f1e3"),
    "9f69650b24a415f33a001545e98654fdf22d11cee1700ed78f48439c0b7bac5f": ("tree_domain_b2", "domain", "1c7fff6ff4b8fd10"),
    "d13dc756078d4cda375718e985402cedbcb12913bf691c57447e173922d62426": ("tree_domain_b3", "domain", "1c7fff6ffc98f0a6"),
}
TREE_VERTICES = {
    "3e1c8132e3f4079b21f309bf419f6ededa906d3e495c5fdd26d1997f5f6b957b": "tree_vertex_a1",
    "6e89ae8344e69d72b06031d69406cfaa6051d1af9676996c4cb8d05e270edef2": "tree_vertex_a2",
    "82ff90fa0d9fda3e568fef232fc5c9183df4211c322f546aee30cb4d0c76df3d": "tree_vertex_b",
}

def extract(fat):
    targets = {sha:(role,"vertex") for sha,role in {**BLOCKING_VERTICES,**TREE_VERTICES}.items()}
    targets.update({sha:(role,stage) for sha,(role,stage,_) in TREE_STAGES.items()})
    # One traversal for all exact identities. Do not recompute signature
    # compatibility or pick a similar shader if an expected identity is absent.
    report = native_temporal_disassembly(archive_resources(fat), targets=targets)
    for match in report["matches"]:
        expected = TREE_STAGES.get(match["sha256"])
        if expected:
            # Resource aliasing is allowed for identical bytes, but expose
            # any difference from the owner's prior archive inventory.
            match["prior_resource"] = expected[2]
            match["prior_resource_matches"] = match["resource"] == expected[2]
    return report

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--fat", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--analyzer", type=Path)
    args = p.parse_args()
    if args.output.suffix.lower() != ".json" or args.output.resolve() in (
            args.fat.resolve(), args.fat.with_suffix(".dat").resolve()) or args.output.exists():
        p.error("choose a new separate JSON output file")
    try:
        report = extract(args.fat)
    except (OSError, ValueError, RuntimeError) as exc:
        p.error("archive extraction failed: "+type(exc).__name__)
    # Keep the exact original report even if the local compiler is absent.
    digest = hashlib.sha256(json.dumps(report,sort_keys=True).encode("utf-8")).hexdigest()
    report["private_source_sha256"] = digest
    report["failures"] = []
    if report["unmatched"] or any(m["status"]!="ready" for m in report["matches"]):
        report["failures"].append({"stage":"extraction","error_type":"MissingOrFailedShader"})
    try:
        with tempfile.TemporaryDirectory(prefix="fc4-offline-") as tmp:
            analyzer = args.analyzer.resolve() if args.analyzer else build_analyzer(Path(tmp))
            report["vertex_replay"] = analyze_blocking(report,digest,analyzer)
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as exc:
        report["failures"].append({"stage":"vertex_replay","error_type":type(exc).__name__})
        print("Vertex replay failed: "+type(exc).__name__,file=sys.stderr)
    with args.output.open("x", encoding="utf-8") as f:
        json.dump(report,f,indent=2,allow_nan=False)
        f.write("\n")
    print(args.output)
    print("Exact matches:",len(report["matches"]),"/",len(BLOCKING_VERTICES)+len(TREE_VERTICES)+len(TREE_STAGES))
    return 1 if report["failures"] else 0

if __name__=="__main__":
    sys.exit(main())
