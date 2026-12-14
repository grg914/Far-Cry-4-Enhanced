"""Read-only native HUD profile and reticule inventory; no game/SDK needed."""
import argparse
import json
import os
import re
import xml.etree.ElementTree as ET
from pathlib import Path

from reticule_preview import sources, preview, MAX_MOVIE

KEYS = ("HelpCrosshair", "MapIndicatorEnabled", "MinimapOpacity",
        "HudIndicatorsEnabled", "InteractionHUDFeedbacksEnabled")
MAX_PROFILE = 1024 * 1024


def read_profile(path):
    with path.open("rb") as stream:
        raw = stream.read(MAX_PROFILE + 1)
    if not raw or len(raw) > MAX_PROFILE:
        raise ValueError("profile size")
    text = raw.decode("utf-16" if raw.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig")
    if "<!DOCTYPE" in text.upper() or "<!ENTITY" in text.upper():
        raise ValueError("DTD not allowed")
    root = ET.fromstring(text)
    nodes = list(root.iter("ProfileSpecificGameProfile"))
    if len(nodes) != 1:
        raise ValueError("expected one ProfileSpecificGameProfile")
    values = {}
    for key in KEYS:
        val = nodes[0].get(key)
        if val is None:
            values[key] = None
        elif key == "MinimapOpacity":
            values[key] = val if len(val) <= 16 and re.fullmatch(r"(?:0|1)(?:\.\d{1,8})?", val) and 0 <= float(val) <= 1 else "unrecognized"
        else:
            values[key] = val if val in ("0", "1") else "unrecognized"
    return values


def profile_candidates(root):
    # Game profile may be directly in this directory or one account
    # directory below. Do not recursively inventory unrelated documents.
    if not root.is_dir():
        return []
    result = []
    direct = root / "GamerProfile.xml"
    if direct.is_file() and not direct.is_symlink():
        result.append(direct)
    with os.scandir(root) as entries:
        for i, entry in enumerate(entries):
            if i >= 128:
                raise ValueError("profile directory limit")
            if entry.is_dir(follow_symlinks=False):
                p = Path(entry.path) / "GamerProfile.xml"
                if p.is_file() and not p.is_symlink():
                    result.append(p)
    if len(result) > 16:
        raise ValueError("too many profile candidates")
    return sorted(result, key=lambda p: str(p).casefold())


def collect_profiles(paths):
    rows = []
    for i, p in enumerate(paths):
        try:
            rows.append({"candidate": i + 1, "status": "read", "settings": read_profile(p)})
        except (OSError, ValueError, UnicodeError, ET.ParseError):
            rows.append({"candidate": i + 1, "status": "unreadable"})
    return rows


def collect_reticule(data_dir=None, movie=None):
    result = {"status": "not_requested", "variants": {}, "binding_verified": False}
    if not data_dir and not movie:
        return result
    try:
        if movie:
            if movie.name.lower() != "h_reticule.feu":
                raise ValueError("expected h_reticule.feu")
            with movie.open("rb") as f:
                raw = f.read(MAX_MOVIE + 1)
            if len(raw) > MAX_MOVIE:
                raise ValueError("movie size")
            movies = [("unpacked", raw)]
        else:
            if not data_dir.is_dir():
                result["status"] = "data_directory_missing"
                return result
            movies = sources(data_dir)
        for name, raw in movies:
            report, _ = preview(raw, inventory=True)
            result["variants"][name] = report
        result["status"] = "inventoried" if result["variants"] else "target_not_found_in_scanned_archives"
    except (OSError, ValueError, UnicodeError, RuntimeError) as exc:
        # Fixed public categories, never export local paths or raw assets.
        result["status"] = ("lzo_unavailable" if "liblzo2 unavailable" in str(exc)
                            else "inventory_incomplete")
    return result


def main():
    p = argparse.ArgumentParser(description=__doc__)
    profiles = p.add_mutually_exclusive_group(required=True)
    profiles.add_argument("--profile", type=Path)
    profiles.add_argument("--profiles-root", type=Path)
    assets = p.add_mutually_exclusive_group()
    assets.add_argument("--data-dir", type=Path)
    assets.add_argument("--reticule-movie", type=Path)
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--phase", choices=("before", "after", "current"), default="current")
    a = p.parse_args()
    try:
        paths = [a.profile] if a.profile else profile_candidates(a.profiles_root)
        rows = collect_profiles(paths)
        status = "read" if len(rows) == 1 and rows[0]["status"] == "read" else "ambiguous_or_unavailable"
    except (OSError, ValueError):
        rows, status = [], "ambiguous_or_unavailable"
    report = {"schema": 1, "phase": a.phase, "profile_status": status,
              "profiles": rows, "reticule": collect_reticule(a.data_dir, a.reticule_movie),
              "game_verified": False, "global_hud_binding_verified": False}
    # New JSON only, never overwrite a profile, movie, archive or report.
    if a.output.suffix.lower() != ".json":
        p.error("output must be a new JSON file")
    with a.output.open("x", encoding="utf-8") as f:
        json.dump(report, f, indent=2)
        f.write("\n")
    print("HUD evidence saved:", a.output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
