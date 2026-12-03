"""Read-only inventory of unpacked FC4 menu/weapon sources, with no game launch."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import zipfile
MAX_FILE=8*1024*1024
MAX_TOTAL=48*1024*1024
MAX_FILES=500
TEXT={".as",".lua",".xml",".txt",".cfg",".json"}
UI_BINARY={".gfx",".swf",".feu"}
MENU_PATH=re.compile(r"(^|[/_.-])(options?|settings?|frontend|front_end|pausemenu|mainmenu|main_menu|menus?|controls?)([/_.-]|$)",re.I)
UI_DIR=re.compile(r"(^|/)(gfx|ui|interface|menus?|frontend)(/|$)",re.I)
WEAPON_PATH=re.compile(r"(^|[/_.-])(weapons?|archetypes?|weaponproperties)([/_.-]|$)",re.I)
MENU_TEXT=re.compile(rb"AntiAliasingMode|FOVScaleFactor|MouseSensitivity|VideoOptions|GraphicsSettings|SetGameOption|GetGameOption",re.I)
ADS_TEXT=re.compile(rb"aim(?:ing)?[_ ]?sensitivity|ads[_ ]?(?:scale|sensitivity)|ironsight.{0,32}(?:scale|sensitivity)|(?:zoom|aim|look|mouse).{0,24}sensitivity",re.I)
def walk(root):
    if not root.is_dir() or root.is_symlink():raise ValueError("expected unpacked directory")
    for base,dirs,files in os.walk(root,followlinks=False):
        p=Path(base)
        dirs[:]=sorted(x for x in dirs if not (p/x).is_symlink() and x.lower() not in (".git","saves","savegame","savegames"))
        for name in sorted(files):
            f=p/name
            if f.is_symlink() or not f.is_file():continue
            rel=f.relative_to(root).as_posix()
            if f.name.casefold()=="gamerprofile.xml":continue
            ext=f.suffix.lower()
            if ext not in TEXT|UI_BINARY:continue
            ui=bool(MENU_PATH.search(rel) or UI_DIR.search(rel))
            weapon=bool(WEAPON_PATH.search(rel))
            if ext in UI_BINARY and not ui:continue
            if ext in TEXT and not (ui or weapon):continue
            yield rel,f,ext,ui,weapon
def collect(roots,out,include_files=False):
    rows=[];total=0;omitted=0;scanned=0;bundled=[]
    for i,root in enumerate(roots):
        for rel,f,ext,ui,weapon in walk(root):
            scanned+=1
            if scanned>100000:raise ValueError("too many candidate files")
            size=f.stat().st_size
            if size>MAX_FILE:omitted+=1;continue
            raw=f.read_bytes()
            if len(raw)>MAX_FILE:omitted+=1;continue
            categories=[]
            if ext in UI_BINARY and ui:categories.append("native_ui_binary")
            if ext in TEXT and ui and (MENU_PATH.search(rel) or MENU_TEXT.search(raw)):categories.append("menu_source_candidate")
            if ext in TEXT and weapon and ADS_TEXT.search(raw):categories.append("ads_source_candidate")
            if not categories:continue
            if len(rows)>=MAX_FILES or total+len(raw)>MAX_TOTAL:omitted+=1;continue
            total+=len(raw)
            key=f"source_{i+1}/{rel}"
            rows.append({"path":key,"bytes":len(raw),"sha256":hashlib.sha256(raw).hexdigest(),"categories":categories})
            if include_files:bundled.append((key,raw))
    manifest={"schema":1,"roots":len(roots),"candidate_files_scanned":scanned,"included_candidates":rows,"omitted_by_limit":omitted,"files_included":include_files,"engine_binding_verified":False}
    with zipfile.ZipFile(out,"x",compression=zipfile.ZIP_DEFLATED) as z:
        z.writestr("native-source-inventory.json",json.dumps(manifest,indent=2))
        for key,raw in bundled:z.writestr(key,raw)
    return manifest
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--unpacked",required=True,type=Path,nargs="+");p.add_argument("--output",type=Path,required=True)
    p.add_argument("--include-files",action="store_true",help="explicitly include selected original game assets for private local analysis; review ZIP before sharing")
    a=p.parse_args()
    try:
        report=collect(a.unpacked,a.output,a.include_files)
        print("Candidates:",len(report["included_candidates"]),"Omitted:",report["omitted_by_limit"],"ZIP:",a.output)
    except (OSError,ValueError) as e:p.error(str(e))
if __name__=="__main__":main()
