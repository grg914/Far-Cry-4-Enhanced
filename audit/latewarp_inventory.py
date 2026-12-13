"""Static Latewarp inventory. No DLL loading, process access, copying or activation.

Reference: chasmlol/reflex2-warp-lab c29f1c27d216b9abbae4af7fc57222e38c81eeb3,
docs/FINDINGS.md, exact v310.7.0 file digest reported by author.
A match is provenance evidence, NOT a signature or license verification.
"""
import argparse
import hashlib
import json
from pathlib import Path
import stat

from game_preflight import inspect_pe, MAX_FILE
from subresolution_native_locator import sections

REVIEWED_SHA256 = "4cd075c1602458f731480db39c8c84965fb15c36e77c5ecc3304a6c199a893d2"
OPS = ("GetFeatureRequirements", "CreateFeature", "EvaluateFeature", "ReleaseFeature")
INIT_VARIANTS = ("Init", "Init_Ext", "Init_with_ProjectID")
FILENAME = "nvngx_latewarp.dll"


def inventory(data):
    # Reuse the stricter AMD64 DLL section bounds/overlap check before
    # the shared normal/delay import and named-export parser.
    sections(data)
    arch, imports, meta = inspect_pe(data, details=True)
    if arch != "x64":
        raise ValueError("expected x64")
    digest = hashlib.sha256(data).hexdigest()
    by_name = {name: row for row in meta["exports"] for name in row["names"]}
    families = {}
    for api in ("D3D11", "D3D12"):
        prefix = "NVSDK_NGX_" + api + "_"
        rows = {}
        for op in OPS + INIT_VARIANTS:
            row = by_name.get(prefix + op)
            rows[op] = {"kind": row["kind"], "rva": row["rva"],
                        "forwarder": row["forwarder"]} if row else {"kind": "missing"}
        core = all(rows[op]["kind"] == "code" for op in OPS)
        init = any(rows[op]["kind"] == "code" for op in INIT_VARIANTS)
        families[api] = {
            "entries": rows,
            "named_code_core_and_init": core and init,
            "classification": "candidate_export_surface_only" if core and init
                              else "incomplete_or_forwarded_export_surface"
        }
    graphics = [row for row in imports if row["library"] in
                {"d3d11.dll", "d3d12.dll", "d3d12core.dll", "dxgi.dll", "nvcuda.dll", "nvngx.dll"}]
    return {
        "schema": 1, "file": FILENAME, "bytes": len(data), "sha256": digest,
        "reviewed_hash_matches": digest == REVIEWED_SHA256,
        "architecture": arch, "feature_candidate": 15,
        "api_exports": families, "graphics_imports": graphics,
        "all_import_libraries": [{"library": r["library"], "delayed": r["delayed"]} for r in imports],
        "authenticode_verified": False, "license_verified": False,
        "native_d3d11_supported": None, "runtime_executed": False,
        "activation_allowed": False
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dll", type=Path, help="Local authorized copy; read-only")
    args = parser.parse_args()
    try:
        if args.dll.name.casefold() != FILENAME:
            raise ValueError("unexpected DLL filename")
        st = args.dll.lstat()
        if not stat.S_ISREG(st.st_mode) or not 0 < st.st_size <= MAX_FILE:
            raise ValueError("not a bounded regular file")
        # Offline inventory only, not a secure loading or TOCTOU guarantee.
        with args.dll.open("rb") as file:
            data = file.read(MAX_FILE + 1)
        if len(data) != st.st_size or len(data) > MAX_FILE:
            raise ValueError("file changed or oversized")
        report = inventory(data)
    except (OSError, ValueError, UnicodeError) as e:
        print(json.dumps({"schema": 1, "error": str(e), "activation_allowed": False}))
        return 2
    print(json.dumps(report, indent=2))
    return 0 if report["reviewed_hash_matches"] else 3


if __name__ == "__main__":
    raise SystemExit(main())
