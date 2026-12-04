"""Explicit standalone hardware test runner, never installs anything in the game."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import uuid

PINS = {
    "sl.interposer.dll": "b1d7395aebd7b9722841d64dcf7433680020b6a8e421f851c16d5ba0c2182edf",
    "sl.common.dll": "38eea3b4209afc455636ea372b5933d65fcc13becec6c84d101dcfc4d8648f75",
    "sl.dlss.dll": "18871eea87c90345da97d8109faa81ea7d5840e8d99b51b55b0e46cfa177f84e",
    "nvngx_dlss.dll": "d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e",
}
MODES = ("quality_k", "balanced_k", "performance_m", "dlaa_k")
DEFAULT_MODES = MODES[:3]
CANCEL = "cancel skipped consumer at frame end: HRESULT=0x00000000"
RETIRE = "selected_chain_retirement=verified"
PASS = "PASS: sixteen runtime evaluations, resize, motion and depth decode, deferred publication, native fallback/readback and shutdown"
FRAME = re.compile(r"^frame=(\d+) output=(\d+)x(\d+) finite_rgb=yes\b", re.M)

def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as f:
        for block in iter(lambda: f.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()

def verify_runtime(folder, pins=PINS):
    if not folder.is_dir():
        raise ValueError("runtime folder missing")
    hashes = {}
    for name, expected in pins.items():
        path = folder / name
        if not path.is_file() or path.is_symlink():
            raise ValueError("missing or symlinked runtime file: " + name)
        actual = sha256(path)
        if actual != expected:
            raise ValueError("SHA-256 mismatch: " + name)
        hashes[name] = actual
    return hashes

def check_log(path, mode=None):
    if path.stat().st_size > 2 * 1024 * 1024:
        return False
    data = path.read_text(encoding="utf-8", errors="replace")
    expected = [(str(i), "1920", "1080") if i < 8 else (str(i), "1280", "720")
                for i in range(16)]
    # The original three-mode logs are historical evidence, not proof of
    # the new selected-chain lifecycle. New sessions require the new markers.
    if mode is not None:
        if mode not in MODES or data.splitlines().count(RETIRE)!=1 or CANCEL not in data:
            return False
        if mode=="dlaa_k" and re.findall(r"^render=(\d+)x(\d+) output=(\d+)x(\d+) moving=(yes|no)$",data,re.M)!=[
            ("1920","1080","1920","1080","no"),("1280","720","1280","720","yes")]:
            return False
    return (FRAME.findall(data) == expected and
            re.findall(r"^motion_decode_frame=(\d+) verified_synthetic_readback=yes$", data, re.M) == [str(i) for i in range(8,16)] and
            re.findall(r"^depth_decode_frame=(\d+) reversed_z=yes verified_synthetic_readback=yes$", data, re.M) == [str(i) for i in range(8,16)] and
            data.splitlines().count(PASS) == 1 and
            "intentional boundary rejection:" in data and
            (CANCEL in data or (mode is None and "cancel deferred: HRESULT=0x00000000" in data)) and
            not any(line.startswith("FAIL:") for line in data.splitlines()))

def run_modes(exe, runtime, output, timeout=180, identity="project", *, run=subprocess.run, pins=PINS, modes=DEFAULT_MODES):
    modes=tuple(modes)
    if not modes or len(modes)!=len(set(modes)) or any(mode not in MODES for mode in modes):
        raise ValueError("invalid mode selection")
    exe, runtime, output = Path(exe), Path(runtime), Path(output)
    if not 30 <= timeout <= 600:
        raise ValueError("timeout must be 30..600 seconds")
    if identity != "project" and (not identity.isascii() or not identity.isdecimal()
                                  or len(identity) > 10 or not 1 <= int(identity) <= 0xffffffff):
        raise ValueError("invalid numeric application ID")
    if not exe.is_file() or exe.is_symlink():
        raise ValueError("trusted smoke executable missing")
    dll = exe.with_name("FC4Streamline.dll")
    if not dll.is_file() or dll.is_symlink():
        raise ValueError("FC4Streamline.dll must be beside executable")
    hashes = verify_runtime(runtime, pins)
    project_hashes = {exe.name: sha256(exe), dll.name: sha256(dll)}
    # Refuse any existing output directory; never overwrite prior evidence.
    output.mkdir(parents=False, exist_ok=False)
    result = {"schema": 1, "runtime_sha256": hashes, "kit_sha256": project_hashes,
              "identity_mode": "project_guid" if identity == "project" else "numeric_app_id",
              "timeout_seconds": timeout, "modes": [], "all_passed": False,
              "validation_scope": "standalone synthetic smoke only; not Far Cry 4 integration"}
    def save():
        temp = output / "summary.tmp"
        temp.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
        temp.replace(output / "summary.json")
    save()
    stop = False
    for mode in modes:
        index=MODES.index(mode)
        if stop:
            result["modes"].append({"mode": mode, "status": "skipped_after_fault"})
            save()
            continue
        log = output / (mode + ".log")
        row = {"mode": mode, "log": log.name, "exit_code": None, "status": "failed"}
        try:
            with log.open("xb") as f:
                completed = run([str(exe.resolve()), str(runtime.resolve()), identity, str(index)],
                                cwd=str(exe.resolve().parent), stdout=f, stderr=subprocess.STDOUT,
                                timeout=timeout, check=False, shell=False)
            row["exit_code"] = completed.returncode
            row["complete_log"] = check_log(log,mode)
            if completed.returncode == 0 and row["complete_log"]:
                row["status"] = "passed"
            elif completed.returncode < 0 or completed.returncode in (16, 17, 18) or completed.returncode > 255:
                row["status"] = "device_or_process_fault"
                stop = True
        except subprocess.TimeoutExpired:
            row["status"] = "timeout"
            stop = True
        except OSError as exc:
            row["status"] = "launch_or_io_error"
            row["error_type"] = type(exc).__name__
            stop = True
        result["modes"].append(row)
        save()
        print(mode + ": " + row["status"], flush=True)
    result["all_passed"] = all(row["status"] == "passed" for row in result["modes"])
    save()
    return result

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("runtime", type=Path, help="trusted directory containing four pinned NVIDIA DLLs")
    parser.add_argument("--exe", type=Path, default=Path(__file__).resolve().with_name("fc4_rtx_smoke.exe"))
    parser.add_argument("--output", type=Path, help="new result directory (must not exist)")
    parser.add_argument("--timeout", type=int, default=180)
    parser.add_argument("--app-id", default="project", help="default: standalone project GUID; otherwise your assigned numeric ID")
    parser.add_argument("--mode", choices=(*MODES,"all"), action="append",
                        help="repeat for selected modes; all includes DLAA; default retains the three SR modes")
    args = parser.parse_args()
    if os.name != "nt":
        parser.error("hardware session requires Windows")
    output = (args.output or (Path.cwd() / ("rtx-smoke-" + uuid.uuid4().hex))).resolve()
    try:
        modes=tuple(args.mode or DEFAULT_MODES)
        if "all" in modes:
            if modes!=("all",):raise ValueError("--mode all must be used alone")
            modes=MODES
        result = run_modes(args.exe.resolve(strict=True), args.runtime.resolve(strict=True),
                           output, args.timeout, args.app_id,modes=modes)
    except (OSError, ValueError) as exc:
        print("Stopped: " + str(exc), file=sys.stderr)
        return 2
    print("Results: " + str(output))
    return 0 if result["all_passed"] else 1

if __name__ == "__main__":
    sys.exit(main())
