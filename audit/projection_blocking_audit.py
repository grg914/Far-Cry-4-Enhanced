"""Private offline extraction of the exact blockers in the 00a77f4 live report.

No game launch, DLL injection, compilation, original bytecode export or upload.
Keep the resulting original disassembly JSON private; never commit it.
"""
import argparse
import json
from pathlib import Path
import sys

from camera_shader_audit import archive_resources, native_temporal_disassembly

SOURCE_COMMIT = "00a77f4aeab033a57ebcc4cf14daa06f30849489"
TARGETS = {
    "131e8014d9cadc879a8360604a022d6f3ff441398b16f7c5ce7c4120bf49073c": ("projection_refusal_vs", "vertex"),
    "89dc982887cfe6bb1f73fef0e83fcbbc8316cd425065619e2b138c87db881ba0": ("projection_refusal_ps", "pixel"),
    "31a3fd5f8aa119c92642c051b527710e5567214ee615e78df358dbfaf63197dd": ("material_refusal_vs", "vertex"),
    "f20a17bae73ec31e6daa728faa2dbd1b21d858ac682202f3d9adaaba1c7d425c": ("material_refusal_ps", "pixel"),
    "31398f781a2ca6b5ec0c7b3ae765c08e783578e189bdc57a2dcf0746255521ff": ("unregistered_vs", "vertex"),
}


def extract(fat):
    report = native_temporal_disassembly(archive_resources(fat), targets=TARGETS)
    report["source_trial_commit"] = SOURCE_COMMIT
    report["requested_sha256"] = sorted(TARGETS)
    return report


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--fat", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    args = p.parse_args()
    if (args.fat.suffix.lower() != ".fat" or args.output.suffix.lower() != ".json"
            or args.output.exists() or args.output.resolve() in
            (args.fat.resolve(), args.fat.with_suffix(".dat").resolve())):
        p.error("choose a separate new JSON and original FAT/DAT pair")
    try:
        report = extract(args.fat)
        with args.output.open("x", encoding="utf-8") as f:
            json.dump(report, f, indent=2, allow_nan=False)
            f.write("\n")
    except (OSError, ValueError, RuntimeError) as exc:
        p.error("offline extraction failed: " + type(exc).__name__)
    print(args.output)
    print("Exact matches:", len(report["matches"]), "/", len(TARGETS))
    print("Unmatched:", ", ".join(report["unmatched"]) or "none")
    return 1 if report["unmatched"] or any(m["status"] != "ready" for m in report["matches"]) else 0


if __name__ == "__main__":
    sys.exit(main())
