"""One local, read-only audit: no game, SDK, DLL installation or source upload."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from offline_position_audit import read_report, analyze_blocking, BLOCKING_VERTICES
from camera_shader_audit import native_temporal_disassembly
from tree_stage_audit import audit, archive_resources

HERE = Path(__file__).resolve().parent

def cmake_executable():
    found = shutil.which("cmake")
    if found:
        return found
    if os.name == "nt":
        program_files = Path(os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"))
        vswhere = program_files/"Microsoft Visual Studio"/"Installer"/"vswhere.exe"
        if vswhere.is_file():
            run = subprocess.run([str(vswhere), "-latest", "-products", "*",
                "-find", r"Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"],
                capture_output=True, text=True, check=True, timeout=20)
            for line in run.stdout.splitlines():
                path = Path(line.strip())
                if path.is_file():
                    return str(path)
    raise ValueError("CMake not found in PATH or Visual Studio")

def build_analyzer(directory):
    cmake = cmake_executable()
    args = [cmake, "-S", str(HERE/"offline-analyzer"), "-B", str(directory)]
    if os.name == "nt":
        args += ["-A", "x64"]
    else:
        args += ["-DCMAKE_BUILD_TYPE=Release"]
    subprocess.run(args, check=True, timeout=120, stdout=sys.stderr)
    subprocess.run([cmake, "--build", str(directory), "--config", "Release"],
                   check=True, timeout=180, stdout=sys.stderr)
    exe = "offline_position_audit.exe" if os.name == "nt" else "offline_position_audit"
    for candidate in (directory/"Release"/exe, directory/exe):
        if candidate.is_file():
            subprocess.run([str(candidate), "--self-test"], check=True, timeout=20)
            return candidate
    raise ValueError("offline analyzer not built")

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--report", type=Path, help="Optional existing private report; missing file is regenerated from the local archive")
    p.add_argument("--fat", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--analyzer", type=Path)
    args = p.parse_args()
    if args.output.suffix.lower()!=".json" or args.output.resolve() in (
        args.report.resolve() if args.report else None, args.fat.resolve(), args.fat.with_suffix(".dat").resolve()):
        p.error("use a separate JSON output path")
    result = {"schema": 1, "scope": "private_blocking_shader_audit", "activation_allowed": False}
    failures = []
    try:
        if args.report and args.report.is_file():
            report, digest = read_report(args.report)
        else:
            report = native_temporal_disassembly(archive_resources(args.fat), targets={sha:(role,"vertex") for sha,role in BLOCKING_VERTICES.items()})
            digest = hashlib.sha256(json.dumps(report, sort_keys=True).encode("utf-8")).hexdigest()
        with tempfile.TemporaryDirectory(prefix="fc4-offline-") as tmp:
            exe = args.analyzer.resolve() if args.analyzer else build_analyzer(Path(tmp))
            result["vertex_replay"] = analyze_blocking(report, digest, exe)
    except (ValueError, OSError, subprocess.SubprocessError, RuntimeError) as exc:
        failures.append({"stage": "vertex_replay", "error_type": type(exc).__name__})
        print("Vertex replay failed: "+str(exc), file=sys.stderr)
    try:
        result["tree_stage_candidates"] = audit(archive_resources(args.fat))
    except (ValueError, OSError, RuntimeError) as exc:
        failures.append({"stage": "tree_stage_candidates", "error_type": type(exc).__name__})
        print("Tree scan failed: "+str(exc), file=sys.stderr)
    result["failures"] = failures
    # Exclusive creation prevents overwriting the original private report.
    with args.output.open("x", encoding="utf-8") as f:
        json.dump(result, f, indent=2, allow_nan=False)
        f.write("\n")
    print(args.output)
    return 1 if failures else 0

if __name__ == "__main__":
    sys.exit(main())
