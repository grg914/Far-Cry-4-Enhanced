"""Supervised offline campaign across FC4 main game and DLC, one results ZIP."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time
import uuid
import zipfile
import xml.etree.ElementTree as ET

import diagnostic_session as ds
from subresolution_experiment import bounded, parse_profile, dims, variants
from analyze_runtime_report import analyze_files

KIT=Path(__file__).resolve().parent
ULTRA=("GeometryQuality","TerrainQuality","VegetationQuality","WaterQuality","EnvironmentQuality","PostFxQuality","LightingQuality")
PHASES=("main_baseline","yetis_baseline","durgesh_baseline","hurk_deluxe","syringe","main_aa_off","main_quality_resolution","main_root_subresolution","main_fov_175","main_ultra")
FOCUSED="main_aa_off_subresolution"
OPTIONAL={"hurk_deluxe","syringe"}
LABELS={
    "main_baseline":"Kyrat / campagne principale",
    "yetis_baseline":"Vallee des Yetis",
    "durgesh_baseline":"Escape from Durgesh Prison (solo)",
    "hurk_deluxe":"Hurk Deluxe (mission solo, if available)",
    "syringe":"Syringe mission (solo, if available)",
    "main_aa_off":"Kyrat / AA off request",
    "main_quality_resolution":"Kyrat / nested quality resolution",
    "main_root_subresolution":"Kyrat / experimental root subresolution",
    "main_fov_175":"Kyrat / FOV factor 1.75",
    "main_ultra":"Kyrat / Ultra quality",
    FOCUSED:"Kyrat / AA off + root subresolution",
}

def digest(raw):
    return hashlib.sha256(raw).hexdigest()

def build_phases(raw):
    _,r,q=parse_profile(raw)
    display=dims(r)
    w,h=(display[0]*2//3,display[1]*2//3)
    if (w,h)==dims(q):
        w,h=display[0]//2,display[1]//2
    res,meta=variants(raw,w,h)
    if "AntiAliasingMode" not in r.attrib or "FOVScaleFactor" not in r.attrib:
        raise ValueError("profile missing AA/FOV fields")
    def changed(render,quality):
        root,rr,qq=parse_profile(raw)
        for node,edits in ((rr,render),(qq,quality)):
            for key,val in edits.items():
                if key not in node.attrib:raise ValueError("profile missing "+key)
                node.set(key,val)
        return ET.tostring(root,encoding="utf-8")
    phases={name:raw for name in PHASES[:5]}
    phases.update(main_aa_off=changed({"AntiAliasingMode":"0"},{}),
                  main_quality_resolution=res["quality_fields"],
                  main_root_subresolution=res["experimental_root_fields"],
                  main_fov_175=changed({"FOVScaleFactor":"1.75"},{}),
                  main_ultra=changed({}, {k:"ultrahigh" for k in ULTRA if k in q.attrib}))
    return phases,{"display_request":list(display),"internal_request":[w,h],
                   "baseline_aa":r.get("AntiAliasingMode"),"baseline_fov":r.get("FOVScaleFactor"),
                   "ultra_fields_present":[k for k in ULTRA if k in q.attrib],
                   "ultra_fields_missing":[k for k in ULTRA if k not in q.attrib]}

def build_focused(raw):
    _,r,q=parse_profile(raw)
    display=dims(r);w,h=display[0]*2//3,display[1]*2//3
    if not (64<=w<display[0] and 64<=h<display[1] and w*display[1]==h*display[0]):raise ValueError("unsupported 2/3 extent")
    if r.get("Quality")!="custom" or q.get("id")!="custom" or "AntiAliasingMode" not in r.attrib or any(k in r.attrib for k in ("EnableSubResolution","SubResolutionX","SubResolutionY")):raise ValueError("unsupported original profile for focused trial")
    root,rr,_=parse_profile(raw)
    for k,val in {"AntiAliasingMode":"0","EnableSubResolution":"1","SubResolutionX":str(w),"SubResolutionY":str(h)}.items():rr.set(k,val)
    return {FOCUSED:ET.tostring(root,encoding="utf-8")},{"display_request":list(display),"internal_request":[w,h],"baseline_aa":r.get("AntiAliasingMode"),"baseline_fov":r.get("FOVScaleFactor"),"focused":True}

def find_profile():
    roots=[Path.home()/"Documents",Path.home()/"OneDrive"/"Documents"]
    try:
        import winreg
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER,r"Software\Microsoft\Windows\CurrentVersion\Explorer\User Shell Folders") as k:
            roots.append(Path(os.path.expandvars(winreg.QueryValueEx(k,"Personal")[0])))
    except (OSError,ImportError):pass
    found=set()
    for root in roots:
        base=root/"My Games"/"Far Cry 4"
        if base.is_dir():
            for p in base.glob("**/GamerProfile.xml"):
                if p.is_file() and not p.is_symlink():found.add(p.resolve())
    if len(found)==1:return next(iter(found))
    print("No unique GamerProfile.xml found. Candidates:",*(str(p) for p in sorted(found)),sep="\n")
    return Path(input("Full path to GamerProfile.xml: ").strip().strip('"'))

def check_profile(p):
    if p.name.casefold()!="gamerprofile.xml" or p.is_symlink() or not p.is_file():
        raise ValueError("select an existing non-symlink GamerProfile.xml")
    return p.resolve(strict=True)

def replace_profile(path,raw,*,expected_raw=None):
    ds.require_closed()
    check_profile(path)
    fd,tmp=tempfile.mkstemp(prefix=".fc4-validation-",suffix=".tmp",dir=path.parent)
    try:
        with os.fdopen(fd,"wb") as f:
            f.write(raw);f.flush();os.fsync(f.fileno())
        # For profile Apply/Restore, refuse later changes even after receipt
        # and temp-file preparation. Caller must exclude concurrent writers;
        # this is not a filesystem CAS and cannot close the final race.
        if expected_raw is not None:
            ds.require_closed()
            check_profile(path)
            if bounded(path)!=expected_raw:raise ValueError("profile changed before replacement")
        os.replace(tmp,path)
    finally:
        if os.path.exists(tmp):os.unlink(tmp)

def snapshot(path):
    try:
        raw=bounded(path)
        _,r,q=parse_profile(raw)
        keys=("ResolutionX","ResolutionY","AntiAliasingMode","FOVScaleFactor","EnableSubResolution","SubResolutionX","SubResolutionY")
        return {"sha256":digest(raw),"render":{k:r.get(k) for k in keys},
                "quality":{k:q.get(k) for k in ("ResolutionX","ResolutionY",*ULTRA)}}
    except (OSError,ValueError,ET.ParseError) as e:
        return {"error":type(e).__name__}

def write_json(path,obj):
    path.write_text(json.dumps(obj,indent=2,allow_nan=False)+"\n",encoding="utf-8")

def recover_profile(profile,backup,expected,*,expected_current=None):
    original=bounded(backup)
    if digest(original)!=expected:raise ValueError("backup hash mismatch")
    parse_profile(original)
    current=bounded(profile)
    if expected_current is not None and current!=expected_current:
        raise ValueError("profile changed since recovery approval")
    if current!=original:
        replace_profile(profile,original,expected_raw=current)
    if bounded(profile)!=original:raise ValueError("profile restoration verification failed")

def recovery_inputs(campaign_dir,requested_profile=None):
    # Accept the original v0.55 receipt format; never redirect its backup to
    # another user/account profile or accept an arbitrary backup filename.
    recovery=json.loads(bounded(campaign_dir/"recovery.json",16384))
    if (not isinstance(recovery,dict) or recovery.get("backup")!="original.GamerProfile.xml"
        or not isinstance(recovery.get("profile"),str)
        or not isinstance(recovery.get("sha256"),str)
        or len(recovery["sha256"])!=64
        or any(c not in "0123456789abcdef" for c in recovery["sha256"])):
        raise ValueError("invalid campaign recovery receipt")
    recorded=Path(recovery["profile"])
    if not recorded.is_absolute():raise ValueError("receipt profile must be absolute")
    profile=check_profile(recorded)
    if requested_profile is not None and check_profile(requested_profile)!=profile:
        raise ValueError("requested profile differs from recovery receipt")
    backup=campaign_dir/recovery["backup"]
    if backup.is_symlink() or not backup.is_file():raise ValueError("invalid recovery backup")
    original=bounded(backup)
    if digest(original)!=recovery["sha256"]:raise ValueError("backup hash mismatch")
    parse_profile(original)
    return profile,backup,recovery["sha256"]

def package(folder,summary):
    write_json(folder/"summary.json",summary)
    dest=folder.with_name(folder.name+".zip")
    with zipfile.ZipFile(dest,"x",compression=zipfile.ZIP_DEFLATED) as z:
        z.write(folder/"summary.json","summary.json")
        for name in (*PHASES,FOCUSED):
            report=folder/name/"report.json"
            for p in (report,ds.marker_for(report),*ds.trace_paths(report)):
                if p.is_file() and not p.is_symlink() and p.stat().st_size<=4_000_000:
                    z.write(p,name+"/"+p.name)
    return dest

def run_phase(folder,report,frames,name,ask=input,*,dense_surface=False,spatial_preview=False):
    ds.require_closed()
    proc=ds.start_game(folder,report,frames,True,True,
                       focused_camera=name==FOCUSED,dense_surface=dense_surface,spatial_preview=spatial_preview)
    print("Phase:",LABELS[name],". Select this content in SOLO only.",flush=True)
    print("Use the same Kyrat scene for all main_* phases. Look at a fixed landmark, then rotate and walk.",flush=True)
    answer=ask("Once gameplay is loaded, press Enter and return to the game (5-second countdown); q to skip: ").strip().lower()
    if answer!="q":
        time.sleep(5)
        ds.trigger(report)
        print("Capturing. Continue playing until the report is written.",flush=True)
        deadline=time.monotonic()+600
        while time.monotonic()<deadline:
            if report.is_file() and report.with_name(report.name+".active.json").is_file():break
            time.sleep(1)
        print("Capture files found." if report.is_file() else "Capture timeout: keep the logs.",flush=True)
    print("Close Far Cry 4 completely. Do not change graphics settings.",flush=True)
    while True:
        ask("When the game is closed, press Enter: ")
        try:ds.require_closed();break
        except ValueError:print("Game still running; close it first.",flush=True)
    result={"report_exists":report.is_file(),"skipped":answer=="q","process_exit":proc.poll(),
            "content_user_confirmed":False}
    if result["report_exists"]:
        result["content_user_confirmed"]=ask("Confirm requested content was actually loaded in SOLO [y/N]: ").strip().lower()=="y"
        if name==FOCUSED and spatial_preview:
            answer=ask("After capture, did the scene fill the screen without stretched edges, with HUD in normal position? [y/n/uncertain]: ").strip().lower()
            result["spatial_visual_confirmation"]=answer if answer in ("y","n") else "uncertain"
        try:
            analysis=analyze_files(report,KIT)
            result["observations"]=analysis["observations"]
            result["evidence_summary"]=analysis["evidence_summary"]
            result["trace_event_count"]=(analysis.get("pass_trace") or {}).get("event_count",0)
            result["discovery_event_count"]=(analysis.get("discovery_trace") or {}).get("event_count",0)
            result["camera_inventory_present"]=analysis.get("camera_inventory") is not None
            if name==FOCUSED:
                surface=analysis.get("surface_probe") or {}
                result["focused_surface_state"]=surface.get("state")
                result["dense_statistics"]=surface.get("dense_statistics")
                result["write_binding_leads"]=surface.get("write_binding_leads")
                deps=analysis.get("position_dependencies")
                result["position_dependency_samples"]=None if deps is None else [
                    {"sha256":s["sha256"],"command_ordinal":s["command_ordinal"],
                     "available":s["available"],"matrix_dependency_candidates":s["matrix_dependency_candidates"]}
                    for s in deps["samples"]]
            result["late_event_count"]=(analysis.get("late_trace") or {}).get("event_count",0)
            result["backbuffer_draw_count"]=len((analysis.get("late_trace") or {}).get("backbuffer_draws",[]))
        except (ValueError,KeyError,TypeError,OSError) as e:result["analysis_error"]=type(e).__name__
    if name in ("main_fov_175","main_ultra"):
        result["visual_observation"]=ask("Visual observation (changed / unchanged / uncertain): ").strip().lower()[:30]
    return result

def campaign(folder,profile,out,frames,ask=input,*,focused=False,dense_surface=False,spatial_preview=False,allow_unsafe_subresolution=False):
    if spatial_preview and not focused:raise ValueError("spatial preview requires focused mode")
    if dense_surface and not focused:raise ValueError("dense surface requires focused mode")
    if focused and not allow_unsafe_subresolution:raise ValueError("focused root subresolution quarantined after persistent rendering corruption; explicit --allow-unsafe-subresolution required")
    ds.require_closed()
    profile=check_profile(profile)
    raw=bounded(profile)
    phases,meta=build_focused(raw) if focused else build_phases(raw)
    if not allow_unsafe_subresolution:
        phases.pop("main_root_subresolution",None)
        meta["root_subresolution_quarantined"]=True
    if not 1<=frames<=36000:raise ValueError("frames must be 1..36000")
    if dense_surface and meta["internal_request"][0]*meta["internal_request"][1]>8388608:
        raise ValueError("requested focused extent exceeds dense surface cap")
    print("Profile:",profile,"\nPhases:",", ".join(phases),"\nInternal resolution request:",meta["internal_request"],flush=True)
    if dense_surface:print("One-shot full depth/motion readback and aggregate write-binding observations; diagnostic only.",flush=True)
    print("Backup and restore original profile. The game may autosave; use suitable single-player saves. No save files touched by tool. One launch in focused mode; otherwise up to ten. One ZIP. No multiplayer.",flush=True)
    if ask("Authorize temporary profile changes and three diagnostic DLLs? [y/N] ").strip().lower()!="y":return None
    out.mkdir(parents=True,exist_ok=False)
    backup=out/"original.GamerProfile.xml"
    ds.exclusive_write(backup,raw)
    expected=digest(raw)
    recovery={"profile":str(profile),"backup":backup.name,"sha256":expected}
    ds.exclusive_write(out/"recovery.json",json.dumps(recovery,indent=2).encode())
    summary={"dense_surface_requested":dense_surface,"spatial_preview_requested":spatial_preview,"schema":1,"diagnostic_only":True,"activation_allowed":False,"requests":meta,"phases":{},"cleanup":"not_attempted","profile_restored":False,
             "multiplayer":"not_tested","rtx_standalone":"previous_validation_not_repeated"}
    installed=False;profile_touched=False
    try:
        if bounded(profile)!=raw:raise ValueError("profile changed since approval")
        ds.install(folder,KIT);installed=True
        for name,data in phases.items():
            if name in OPTIONAL and ask("Test optional content "+LABELS[name]+"? [y/N] ").strip().lower()!="y":
                summary["phases"][name]={"skipped":True,"content_user_confirmed":False};continue
            phase_dir=out/name;phase_dir.mkdir()
            profile_touched=True
            replace_profile(profile,data)
            row={"requested":snapshot(profile),"identical_to_baseline":data==raw}
            summary["phases"][name]=row
            row.update(run_phase(folder,phase_dir/"report.json",frames,name,ask,dense_surface=dense_surface,spatial_preview=spatial_preview))
            row["profile_after_exit"]=snapshot(profile)
            write_json(out/"summary.json",summary)
    except (OSError,ValueError,KeyboardInterrupt,EOFError,subprocess.SubprocessError) as e:
        summary["interruption"]=type(e).__name__
        print("Campaign stopped:",str(e),file=sys.stderr)
    finally:
        try:
            ds.require_closed()
            if profile_touched:recover_profile(profile,backup,expected)
            summary["profile_restored"]=digest(bounded(profile))==expected
        except (OSError,ValueError,ET.ParseError):
            print("Profile NOT restored. Close game and use --recover",file=sys.stderr)
        if installed:
            try:
                ds.require_closed()
                cleanup=ds.uninstall(folder)
                summary["cleanup"]="partial" if cleanup["retained"] else "complete"
            except (OSError,ValueError):
                print("DLL cleanup incomplete; close game and use --recover",file=sys.stderr)
        dest=package(out,summary)
    print("Return only:",dest,flush=True)
    if not summary["profile_restored"] or summary["cleanup"]!="complete":
        print("Keep the campaign folder for recovery. Do not upload original.GamerProfile.xml.",file=sys.stderr)
    return dest

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("bin",type=Path)
    p.add_argument("--profile",type=Path)
    p.add_argument("--output",type=Path)
    p.add_argument("--frames",type=int,default=1200)
    p.add_argument("--confirm-experimental",action="store_true")
    p.add_argument("--spatial-preview",action="store_true",help="experimental SDR bilinear replacement, not DLSS; requires --focused")
    p.add_argument("--focused",action="store_true",help="only AA off + root subresolution in Kyrat")
    p.add_argument("--dense-surface",action="store_true",help="one-shot aggregate depth/motion coverage and write leads; requires --focused")
    p.add_argument("--allow-unsafe-subresolution",action="store_true",help="explicit opt-in to quarantined root subresolution; may corrupt rendering; not recommended")
    p.add_argument("--recover",type=Path,help="campaign directory, restore original profile and remove matching DLLs")
    a=p.parse_args()
    if os.name!="nt" or not a.confirm_experimental:p.error("Windows only; --confirm-experimental required")
    folder=a.bin.resolve(strict=True)
    os.environ["FC4_ENHANCED_FPS"]="1"
    os.environ["FC4_ENHANCED_DISCOVERY_TRACE"]="1"
    if a.focused and not a.allow_unsafe_subresolution:p.error("focused root subresolution quarantined: do not retry until the v0.55 report has been analyzed")
    if a.spatial_preview and (not a.focused or a.recover):p.error("--spatial-preview requires --focused without --recover")
    if a.dense_surface and (not a.focused or a.recover):p.error("--dense-surface requires --focused without --recover")
    if a.recover:
        ds.require_closed()
        profile,backup,expected=recovery_inputs(a.recover,a.profile)
        current=bounded(profile)
        print("Current profile SHA256:",digest(current),"\nOriginal backup SHA256:",expected)
        if input(f"Restore {profile} from {backup} (replaces current settings) and remove diagnostic DLLs? [y/N] ").lower().strip()!="y":return
        recover_profile(profile,backup,expected,expected_current=current)
        if (folder/ds.RECEIPT).exists():print(ds.uninstall(folder))
    else:
        profile=a.profile or find_profile()
        output=(a.output or Path.cwd()/("fc4-validation-"+uuid.uuid4().hex)).resolve()
        campaign(folder,profile,output,a.frames,focused=a.focused,dense_surface=a.dense_surface,spatial_preview=a.spatial_preview,allow_unsafe_subresolution=a.allow_unsafe_subresolution)

if __name__=="__main__":
    try:main()
    except (OSError,ValueError,ET.ParseError,KeyError,subprocess.SubprocessError) as e:
        print("Validation stopped:",e,file=sys.stderr);sys.exit(1)
