"""Replay existing private tree report, without reopening game archives.

Only the standalone CPU analyzer is built (unless --analyzer is provided).
No game, SDK, DLL installation or shader text in the output.
"""
import argparse
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from offline_position_audit import read_report, analyze_tree_domains
from run_blocking_audit import build_analyzer


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--report", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--analyzer", type=Path)
    args = p.parse_args()
    if args.output.suffix.lower() != ".json" or args.output.resolve() == args.report.resolve() or args.output.exists():
        p.error("choose a separate new JSON output file")
    try:
        report, digest = read_report(args.report)
        with tempfile.TemporaryDirectory(prefix="fc4-domain-") as tmp:
            exe = args.analyzer.resolve() if args.analyzer else build_analyzer(Path(tmp))
            result = analyze_tree_domains(report, digest, exe)
        with args.output.open("x", encoding="utf-8") as f:
            json.dump(result, f, indent=2, allow_nan=False)
            f.write("\n")
        print(args.output)
        print("Position policies:", "PASS" if result["all_position_policies_satisfied"] else "REFUSED")
        return 0 if result["all_position_policies_satisfied"] else 1
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as exc:
        print("Domain replay failed: "+type(exc).__name__,file=sys.stderr)
        return 1


if __name__=="__main__":
    sys.exit(main())
