"""Experimental diagnostic only. No modification of original game binaries."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import uuid
import zipfile
import time
import ntpath
import re
import math
import stat
import xml.etree.ElementTree as ET
from game_preflight import engine_linkage, inventory, read_txaa_coverage, read_txaa_stack, read_startup_rvas, summarize_txaa_coverage, read_txaa_views, summarize_txaa_views

NAMES = ("FC4Enhanced.dll", "FC4D3D11Bridge.dll", "d3d11.dll")
RECEIPT = "FC4Enhanced-diagnostic-receipt.json"
MAX_DLL = 64 * 1024 * 1024

def regular_file(path, limit):
    s=path.lstat()
    if (not stat.S_ISREG(s.st_mode) or getattr(s,"st_file_attributes",0)&0x400
        or s.st_nlink!=1 or not 0<s.st_size<=limit):
        raise ValueError(f"invalid file: {path.name}")
    return s

def read_regular(path, limit):
    before=regular_file(path,limit)
    with path.open("rb") as f:
        opened=os.fstat(f.fileno())
        if (not os.path.samestat(before,opened) or opened.st_size!=before.st_size
            or opened.st_nlink!=1):
            raise ValueError(f"file identity changed: {path.name}")
        data=f.read(limit+1)
        after=os.fstat(f.fileno())
    current=regular_file(path,limit)
    if (len(data)!=before.st_size or after.st_size!=before.st_size
        or after.st_mtime_ns!=before.st_mtime_ns or current.st_mtime_ns!=after.st_mtime_ns
        or not os.path.samestat(after,current)):
        raise ValueError(f"file changed: {path.name}")
    return data

def hash_file(path):
    return hashlib.sha256(read_regular(path,MAX_DLL)).hexdigest()

def unique_json(pairs):
    result={}
    for key,value in pairs:
        if key in result:raise ValueError("duplicate JSON key")
        result[key]=value
    return result

def read_metadata(path):
    data=json.loads(read_regular(path,4096).decode("utf-8"),object_pairs_hook=unique_json)
    if (not isinstance(data,dict) or type(data.get("schema")) is not int
        or data["schema"]!=1 or data.get("diagnostic_only") is not True):
        raise ValueError("invalid diagnostic metadata")
    hashes=data.get("files")
    if not isinstance(hashes,dict) or set(hashes)!=set(NAMES):
        raise ValueError("unexpected package files")
    for digest in hashes.values():
        if not isinstance(digest,str) or len(digest)!=64 or any(c not in "0123456789abcdef" for c in digest):
            raise ValueError("invalid digest")
    return hashes

def exclusive_write(path, data):
    with path.open("xb") as f:
        f.write(data)
        f.flush()
        os.fsync(f.fileno())

def matching_names(folder):
    return {p.name.casefold() for p in folder.iterdir()}

def load_manifest(kit):
    hashes=read_metadata(kit/"manifest.json")
    for name in NAMES:
        if hash_file(kit/name) != hashes[name]:
            raise ValueError(f"package hash mismatch: {name}")
    return hashes

def read_receipt(folder):
    return read_metadata(folder/RECEIPT)

def install(folder, kit, check=inventory):
    hashes = load_manifest(kit)
    if matching_names(folder) & {n.casefold() for n in (*NAMES,RECEIPT,"dxgi.dll")}:
        raise ValueError("existing diagnostic/mod files; nothing overwritten")
    preflight = check(folder)
    if not preflight["static_checks_pass"]:
        raise ValueError("static preflight failed; run game_preflight.py for details")
    # Record intended hashes before copying. If interrupted, uninstall can
    # remove complete matching files; partial/changed files are preserved.
    receipt = json.dumps({"schema":1,"diagnostic_only":True,"files":hashes},indent=2).encode()
    exclusive_write(folder/RECEIPT,receipt)
    copied=[]
    try:
        for name in NAMES:
            data=read_regular(kit/name,MAX_DLL)
            if hashlib.sha256(data).hexdigest()!=hashes[name]:
                raise ValueError("package changed")
            exclusive_write(folder/name,data)
            copied.append(name)
    except Exception:
        # Never delete a file created by another process or a changed file.
        for name in copied:
            p=folder/name
            try:
                if hash_file(p)==hashes[name]:
                    p.unlink()
            except (OSError,ValueError):
                pass # Preserve changed, missing or non-regular files; keep receipt.
        # Keep receipt for manual recovery if any file remains.
        raise
    return hashes

def uninstall(folder):
    hashes=read_receipt(folder)
    removed, retained=[],[]
    for name in reversed(NAMES):
        p=folder/name
        if not p.exists() and not p.is_symlink():
            continue
        try:
            if hash_file(p)!=hashes[name]:
                retained.append(name)
                continue
            p.unlink()
            removed.append(name)
        except (OSError,ValueError):
            retained.append(name)
    if not retained:
        (folder/RECEIPT).unlink()
    return {"removed":removed,"retained":retained}

def trace_paths(output):
    return [output.with_name(output.name+s) for s in (".guard.log",".bridge.log",".hooks.log",".shaders.csv",".compute.csv",".camera.csv",".active.json",".startup.csv",".txaa-stack.csv",".txaa-coverage.csv",".txaa-views.csv")]

def summary_for(output):
    return output.with_name(output.name+".session-summary.json")

# Windows Application Error 1000: positive evidence only. Do not infer
# normal exit, pre-stable failure, crash cause or a consecutive crash count.
_EVENT_NS="{http://schemas.microsoft.com/win/2004/08/events/event}"
def guard_identity(path):
    if not path.is_file() or path.is_symlink() or path.stat().st_size>1024:
        return None
    line=path.read_text(encoding="ascii").strip()
    m=re.fullmatch(r"game_build_verified pid=([0-9]{1,10}) tid=[0-9]{1,10} value=0x00000000 created=0x([0-9a-fA-F]{16})",line)
    if not m:return None
    pid,ticks=int(m[1]),int(m[2],16)
    return (pid,ticks) if 0<pid<=0xffffffff and ticks else None

def match_application_error(raw,identity,exe):
    if not identity or not raw or len(raw)>4*1024*1024:return None
    # Preserve original XML bytes, BOM and encoding declaration together.
    root=ET.fromstring(raw)
    if root.tag!="Events":return None
    expected=ntpath.normcase(ntpath.normpath(str(exe)))
    matches=[]
    ns=_EVENT_NS
    for event in root.findall(ns+"Event"):
        system=event.find(ns+"System")
        data=event.find(ns+"EventData")
        if system is None or data is None:continue
        provider=system.find(ns+"Provider")
        if provider is None or provider.get("Name")!="Application Error" or system.findtext(ns+"EventID")!="1000" or system.findtext(ns+"Level")!="2":continue
        fields={}
        for item in data.findall(ns+"Data"):
            name=item.get("Name")
            if name in fields:break
            fields[name]=item.text or ""
        else:
            pid=fields.get("ProcessId","");created=fields.get("ProcessCreationTime","")
            code=fields.get("ExceptionCode","").lower()
            if not re.fullmatch(r"0[xX][0-9a-fA-F]{1,8}",pid) or not re.fullmatch(r"0[xX][0-9a-fA-F]{1,16}",created):continue
            if (int(pid,16),int(created,16))!=identity:continue
            if fields.get("AppName","").casefold()!="farcry4.exe" or ntpath.normcase(ntpath.normpath(fields.get("AppPath","")))!=expected:continue
            if not re.fullmatch(r"(?:0x)?[0-9a-f]{8}",code):continue
            record=system.findtext(ns+"EventRecordID","")
            if not re.fullmatch(r"[1-9][0-9]{0,19}",record):continue
            matches.append({"event_id":1000,"event_record_id":int(record),"exception_code":"0x"+code.removeprefix("0x")})
    return matches[0] if len(matches)==1 else None

def query_application_errors():
    # Read-only recent events; no dumps, raw XML export or event-log changes.
    root=os.environ.get("SystemRoot","")
    if os.name!="nt" or not ntpath.isabs(root):
        raise ValueError("Windows event log unavailable")
    command=Path(root)/"System32"/"wevtutil.exe"
    query="*[System[Provider[@Name='Application Error'] and EventID=1000 and TimeCreated[timediff(@SystemTime) <= 86400000]]]"
    result=subprocess.run([str(command),"qe","Application","/q:"+query,
                           "/rd:true","/c:256","/f:xml","/e:Events","/uni:true"],
                          capture_output=True,check=True,timeout=15)
    if result.stderr or len(result.stdout)>4*1024*1024:
        raise ValueError("event query failed or exceeded output budget")
    return result.stdout

def collect_crash_evidence(folder,output):
    evidence={"status":"unclassified","scope":"guarded_process_only",
              "startup_failure_count_allowed":False}
    try:
        identity=guard_identity(output.with_name(output.name+".guard.log"))
        if identity is None or os.name!="nt":return evidence
        hit=match_application_error(query_application_errors(),identity,folder/"FarCry4.exe")
        if hit:evidence.update(status="matched_application_error",**hit)
    except (OSError,ValueError,UnicodeError,ET.ParseError,subprocess.SubprocessError):
        pass
    return evidence

def write_startup_summary(folder,output,result):
    """Metadata only; positive guarded-process evidence, never game-exit inference."""
    names=matching_names(folder)
    remaining=[n for n in (*NAMES,RECEIPT) if n.casefold() in names]
    summary={"schema":1,"diagnostic_only":True,"cleanup":result["cleanup"],
             "log_inventory_final":result.get("log_inventory_final",False),
             "observation_mode":result.get("observation_mode","startup_identity"),
             "report_exists":result.get("report_exists",False),
             "temporary_names_remaining":remaining,
             "temporary_files_absent":not remaining,
             "initial_process_exit":result.get("process_exit"),
             "actual_game_exit_classified":False,"guarded_process_crash_confirmed":False,"activation_allowed":False,
             "logs":[p.name for p in trace_paths(output) if p.is_file() and not p.is_symlink()]}
    if remaining and summary["cleanup"]=="complete":summary["cleanup"]="partial"
    if result.get("interrupted"):summary["interrupted"]=True
    if summary["log_inventory_final"] and summary["cleanup"]=="complete":
        evidence=collect_crash_evidence(folder,output)
        summary["crash_evidence"]=evidence
        summary["guarded_process_crash_confirmed"]=evidence["status"]=="matched_application_error"
    summary["txaa_marker_requested"]=result.get("txaa_marker_requested",False)
    if "trigger_delay_seconds" in result:
        summary["trigger_delay_seconds"]=result["trigger_delay_seconds"]
        summary["frame_marker_requested"]="trigger" in result
    coverage=output.with_name(output.name+".txaa-coverage.csv")
    stack=output.with_name(output.name+".txaa-stack.csv")
    startup=output.with_name(output.name+".startup.csv")
    if coverage.exists():
        try:
            summary["txaa_coverage"]=summarize_txaa_coverage(
                read_txaa_coverage(coverage),
                read_txaa_stack(stack) if stack.exists() else [],
                read_startup_rvas(startup) if startup.exists() else [])
        except (OSError,ValueError,UnicodeError) as exc:
            summary["coverage_error"]=str(exc)
    views=output.with_name(output.name+".txaa-views.csv")
    if views.exists():
        try:
            summary["txaa_views"]=summarize_txaa_views(read_txaa_views(views),read_txaa_stack(stack) if stack.exists() else [])
        except (OSError,ValueError,UnicodeError) as exc:
            summary["views_error"]=str(exc)
    exclusive_write(summary_for(output),(json.dumps(summary,indent=2)+"\n").encode("utf-8"))
    return summary

def marker_for(output):
    return output.with_name(output.name+".start")

def txaa_marker_for(output):
    return output.with_name(output.name+".txaa-gameplay.start")

def trigger_txaa(output):
    marker=txaa_marker_for(output)
    if output.exists() or output.is_symlink() or not output.parent.is_dir():
        raise ValueError("report already exists or parent missing")
    exclusive_write(marker,b"FC4 TXAA gameplay observation\n")
    return {"txaa_marker_requested":True}

def trigger(output):
    marker=marker_for(output)
    if output.exists() or output.is_symlink() or not output.parent.is_dir():
        raise ValueError("report already exists or parent is missing")
    exclusive_write(marker,b"FC4 diagnostic start\n")
    return {"trigger":str(marker)}

def focused_environment(env, *, focused_camera=False, dense_surface=False, spatial_preview=False, publication_trace=False, startup_identity=False, txaa_provenance=False, native_temporal_samples=False):
    # Only explicitly requested child-process flags. Do not inherit a stale
    # focused/dense opt-in from an earlier PowerShell or campaign.
    if native_temporal_samples and not publication_trace:
        raise ValueError("native temporal samples require publication trace")
    env.pop("FC4_ENHANCED_NATIVE_TEMPORAL_SAMPLES",None)
    if native_temporal_samples:env["FC4_ENHANCED_NATIVE_TEMPORAL_SAMPLES"]="1"
    if dense_surface and not focused_camera:
        raise ValueError("dense surface capture requires focused camera")
    if spatial_preview and not focused_camera:
        raise ValueError("spatial preview requires focused camera")
    if publication_trace and (focused_camera or dense_surface or spatial_preview):
        raise ValueError("publication trace must be separate from focused trials")
    if startup_identity and (focused_camera or dense_surface or spatial_preview or publication_trace):
        raise ValueError("startup identity must be separate from frame capture")
    if txaa_provenance and not startup_identity:raise ValueError("TXAA provenance requires startup identity")
    env.pop("FC4_ENHANCED_TXAA_PROVENANCE",None)
    if txaa_provenance:env["FC4_ENHANCED_TXAA_PROVENANCE"]="1"
    env.pop("FC4_ENHANCED_STARTUP_IDENTITY",None)
    if startup_identity:
        env["FC4_ENHANCED_STARTUP_IDENTITY"]="1"
        env.pop("FC4_ENHANCED_DISCOVERY_TRACE",None)
        env.pop("FC4_ENHANCED_FPS",None)
    env.pop("FC4_ENHANCED_PUBLICATION_TRACE",None)
    if publication_trace:
        env["FC4_ENHANCED_PUBLICATION_TRACE"]="1"
        # Same-session chain provenance; this is not the startup-only mode.
        env["FC4_ENHANCED_STARTUP_IDENTITY"]="1"
        env.pop("FC4_ENHANCED_DISCOVERY_TRACE",None)
    env.pop("FC4_ENHANCED_SPATIAL_PREVIEW",None)
    if spatial_preview:env["FC4_ENHANCED_SPATIAL_PREVIEW"]="1"
    env.pop("FC4_ENHANCED_FOCUSED_CAMERA",None)
    env.pop("FC4_ENHANCED_DENSE_SURFACE",None)
    if focused_camera:env["FC4_ENHANCED_FOCUSED_CAMERA"]="1"
    if dense_surface:env["FC4_ENHANCED_DENSE_SURFACE"]="1"
    return env

def start_game(folder, output, frames, constants, manual=False, *, focused_camera=False, dense_surface=False, spatial_preview=False, publication_trace=False, startup_identity=False, txaa_provenance=False, native_temporal_samples=False):
    hashes=read_receipt(folder)
    for name in NAMES:
        if hash_file(folder/name)!=hashes[name]:
            raise ValueError("installed files changed; refusing launch")
    if not 1<=frames<=36000:
        raise ValueError("frames must be 1..36000")
    if output.exists() or output.is_symlink() or not output.parent.is_dir():
        raise ValueError("report path must be new and parent must exist")
    if len(str(marker_for(output) if manual else output))>=1024:
        raise ValueError("report path too long")
    exe=folder/"FarCry4.exe"
    # Verify original game identity again without attempting to defeat launchers.
    from game_preflight import REQUIRED
    for name in ("FarCry4.exe","FC64.dll"):
        if hash_file(folder/name)!=REQUIRED[name.lower()]:
            raise ValueError("game binary changed; refusing launch")
    if startup_identity and (constants or not manual):
        raise ValueError("startup identity requires an untriggered manual session without constants")
    env=focused_environment(os.environ.copy(),focused_camera=focused_camera,dense_surface=dense_surface,spatial_preview=spatial_preview,publication_trace=publication_trace,startup_identity=startup_identity,txaa_provenance=txaa_provenance,native_temporal_samples=native_temporal_samples)
    env.update(FC4_ENHANCED_DIAGNOSTICS="1",FC4_ENHANCED_REPORT=str(output),
               FC4_ENHANCED_REPORT_FRAMES=str(frames),FC4_ENHANCED_CONSTANTS="1" if constants else "0")
    if any(t.exists() or t.is_symlink() or len(str(t))>=1024 for t in trace_paths(output)):
        raise ValueError("trace path exists or too long; choose a new report name")
    env["FC4_ENHANCED_TRACE"]=str(output)
    env["FC4_ENHANCED_DISCOVER_RENDER"]="1"
    env.pop("FC4_ENHANCED_START_MARKER",None)
    if manual:
        marker=marker_for(output)
        if marker.exists() or marker.is_symlink():
            raise ValueError("stale trigger marker; use a new report path")
        env["FC4_ENHANCED_START_MARKER"]=str(marker)
        if not startup_identity:
            print(f"Load a single-player save, then trigger the capture with: python diagnostic_session.py trigger \"{output}\"",flush=True)
    return subprocess.Popen([str(exe)],cwd=folder,env=env)

def launch(folder, output, frames, constants, manual=False, delay=0):
    if not 0<=delay<=900 or (delay and manual):
        raise ValueError("delay must be 0..900 seconds and cannot be combined with --manual")
    p=start_game(folder,output,frames,constants,manual or bool(delay))
    if delay:
        print(f"Automatic capture trigger in {delay} seconds. Load gameplay before then.",flush=True)
        time.sleep(delay)
        trigger(output)
    code=p.wait()
    # The launcher may exit before its game process. Never treat that as
    # completion of capture. Collect after the user closes the game instead.
    if not output.is_file():
        print("Initial process exited. If the game is still open, keep playing, then close it.",flush=True)
        input("After closing Far Cry 4, press Enter to collect the files: ")
    return {"process_exit":code,"report":str(output),"report_exists":output.is_file(),
            "startup_logs":[str(t) for t in trace_paths(output) if t.is_file()],
            "note":"Initial process exit is not necessarily game exit. Close all game/launcher processes before uninstall."}

def require_closed():
    # A successful exit alone is not a valid process inventory. Tasklist
    # can also return informational text, malformed output or no rows.
    import csv
    try:
        result=subprocess.run(["tasklist","/FO","CSV","/NH"],capture_output=True,text=True,
                              check=True,timeout=20)
        if result.stderr.strip():
            raise ValueError("process inventory reported an error")
        rows=list(csv.reader(result.stdout.splitlines(),strict=True))
        if not rows or any(len(row)!=5 or not row[0].strip() or
                           not row[1].isascii() or not row[1].isdigit() or
                           not row[3].isascii() or not row[3].isdigit()
                           for row in rows):
            raise ValueError("invalid process inventory")
    except (OSError,subprocess.SubprocessError,UnicodeError,csv.Error,ValueError) as exc:
        raise ValueError("cannot verify that Far Cry 4 is closed; no file modification allowed") from exc
    if any(row[0].strip().casefold() in {"farcry4.exe","farcry4_d3d11.exe","ige_wpf64.exe"} for row in rows):
        raise ValueError("close Far Cry 4 and its editor first")

def guided(folder, kit, output, frames, *, ask=input, publication_trace=False, startup_identity=False, txaa_provenance=False, native_temporal_samples=False, delay=0, phase=None):
    """One interactive session. Never remove DLLs without explicit confirmation."""
    if type(delay) is not int or not 0<=delay<=60 or (delay and startup_identity):
        raise ValueError("guided delay must be 0..60 seconds and requires frame capture")
    if startup_identity and publication_trace:raise ValueError("select one observation mode")
    if native_temporal_samples and not publication_trace:raise ValueError("native temporal samples require publication trace")
    if txaa_provenance and not startup_identity:raise ValueError("TXAA provenance requires startup identity")
    if not 1<=frames<=36000:
        raise ValueError("frames must be 1..36000")
    if not output.parent.is_dir() or len(str(marker_for(output)))>=1024:
        raise ValueError("invalid report path")
    if any(p.exists() or p.is_symlink() or len(str(p))>=1024
           for p in (output,marker_for(output),txaa_marker_for(output),summary_for(output),*trace_paths(output))):
        raise ValueError("report/marker/trace already exists or too long; choose a new path")
    require_closed()
    if ask("Experimental offline single-player diagnostic only. Install three temporary DLLs? [y/N] ").strip().lower()!="y":
        return {"cancelled":True}
    require_closed()
    install(folder,kit)
    print("Diagnostic installed. Recovery: diagnostic_session.py uninstall with --confirm-experimental.",flush=True)
    result={"report":str(output),"cleanup":"not_attempted",
            "observation_mode":"startup_identity" if startup_identity else ("publication_trace" if publication_trace else "guided")}
    try:
        if startup_identity:
            print("Startup identity only: load a single-player save, then close the game normally. Do not trigger a frame capture.",flush=True)
            if txaa_provenance:
                print("TXAA provenance: keep native TXAA enabled. A separate gameplay marker arms only lightweight TXAA observation.",flush=True)
                process=start_game(folder,output,frames,False,True,startup_identity=True,txaa_provenance=True)
            else:process=start_game(folder,output,frames,False,True,startup_identity=True)
        elif publication_trace:
            if phase:
                print(f'In the native Options menu, set AA to {phase}. Keep all other graphics settings and resolution unchanged.',flush=True)
            else:print('Publication observation only: keep original render resolution and graphics settings.',flush=True)
            if native_temporal_samples:
                result["observation_mode"]="native_temporal_samples"
                process=start_game(folder,output,frames,True,True,publication_trace=True,native_temporal_samples=True)
            else:process=start_game(folder,output,frames,True,True,publication_trace=True)
        else:process=start_game(folder,output,frames,True,True)
        if txaa_provenance:
            if ask("Load your single-player save, then return here and press Enter to mark gameplay (q to skip): ").strip().lower()!="q":
                result.update(trigger_txaa(output))
                print("TXAA marker requested. Return to active gameplay, then close normally. No full frame capture.",flush=True)
        if not startup_identity:
            result["trigger_delay_seconds"]=delay
            prompt=("Load your single-player save, then return here and press Enter to capture (q to skip): "
                    if not delay else f"Load your save. Press Enter for a {delay}-second delayed capture (q to skip): ")
            if ask(prompt).strip().lower()!="q":
                if delay:
                    print(f"Return to active gameplay now. Keep moving the camera; the capture marker is written in {delay} seconds.",flush=True)
                    time.sleep(delay)
                result.update(trigger(output))
                if not delay:
                    print("Capture requested. Return to the game until the report is created, then close the game.",flush=True)
                else:
                    print("Capture marker written. Keep playing until the report is created, then close the game.",flush=True)
        result["process_exit"]=process.wait()
        # The original process may have restarted via the official launcher.
        # Never infer that all game processes stopped from wait() alone.
        result["log_inventory_final"]=False
        if ask("Close ALL Far Cry 4 and launcher processes. Remove temporary DLLs now? [y/N] ").strip().lower()=="y":
            require_closed()
            result["log_inventory_final"]=True
            result.update(uninstall(folder))
            result["cleanup"]="partial" if result["retained"] else "complete"
        # The launched process can exit before the official launcher starts
        # the actual game. Enumerate after the closure confirmation, not
        # immediately after wait(). Without confirmation this is provisional.
        result["report_exists"]=output.is_file()
        result["startup_logs"]=[str(t) for t in trace_paths(output) if t.is_file()]
        if result["report_exists"]:
            from analyze_runtime_report import analyze_files
            import csv
            try:
                result["analysis"]=analyze_files(output,kit)
            except (OSError,ValueError,KeyError,TypeError,csv.Error) as e:
                result["analysis_error"]=str(e)
    except (KeyboardInterrupt,EOFError):
        result["interrupted"]=True
        result["log_inventory_final"]=False
        result["report_exists"]=output.is_file()
        result["startup_logs"]=[str(t) for t in trace_paths(output) if t.is_file()]
    finally:
        if result["cleanup"]!="complete":
            print("Temporary files may remain. Close the game and run the explicit uninstall command.",file=sys.stderr,flush=True)
    if startup_identity or publication_trace:
        try:
            summary=write_startup_summary(folder,output,result)
            result["session_summary"]=str(summary_for(output))
            if summary["temporary_names_remaining"] and result["cleanup"]=="complete":
                result["cleanup"]="partial"
                result["retained"]=summary["temporary_names_remaining"]
        except (OSError,ValueError) as exc:
            result["session_summary_error"]=str(exc)
    return result

def integration_archive_path(output):
    return output.with_name(output.name+".integration.zip")

def integration_coverage(result):
    """Presence and numerical leads only; not a release or activation gate."""
    a=result.get("analysis") or {}
    surface=a.get("surface_probe") or {}
    geometry=surface.get("geometry_pixel_constants") or {}
    pair=surface.get("native_motion_pair_statistics") or {}
    camera=a.get("camera_inventory") or {}
    positions=a.get("position_dependencies") or {}
    trace=a.get("pass_trace") or {}
    color=trace.get("precompose_color_leads") or {}
    intervals=surface.get("observation_interval_lead") or {}
    lum=surface.get("luminance_window_lead") or {}
    repro=a.get("reprojection_evidence") or {}
    matrix=a.get("motion_matrix_sample") or {}
    timings=a.get("present_intervals") or {}
    present=trace.get("publication_present_links") or {}
    rows={
        "cleanup":result.get("cleanup")=="complete" and result.get("log_inventory_final") is True,
        "parsed_report":bool(a) and not result.get("analysis_error"),
        "native_depth_motion_pair":surface.get("native_split") is True and surface.get("state")==3,
        "same_interval_color_pair":intervals.get("same_observed_interval") is True and surface.get("color_state")==3,
        "geometry_ps_constants":geometry.get("state")==3 and geometry.get("matches_extent") is True,
        "geometry_sampler_bindings":bool((surface.get("geometry_sampling_lead") or {}).get("samplers")),
        "geometry_texture_bindings":bool((surface.get("geometry_sampling_lead") or {}).get("textures")),
        "camera_samples":any(s.get("state")==3 for s in camera.get("samples",[])),
        "camera_upload_byte_comparison":((a.get("camera_upload_comparison") or {}).get("matched",0)+(a.get("camera_upload_comparison") or {}).get("different",0))>0,
        "position_dependencies":any(s.get("available") is True for s in positions.get("samples",[])),
        "motion_matrix":matrix.get("state")==3 and matrix.get("command_ordinal")==((surface.get("ordinals") or [0,0])[1]),
        "moving_camera_numeric_lead":(repro.get("incoming_branch_summary") or {}).get("camera",{}).get("nontrivial_motion_candidate") is True,
        "full_motion_pair":pair.get("state")==3,
        "nonzero_motion_observed":pair.get("state")==3 and pair.get("input_nonzero",0)>0,
        "nonzero_passthrough_candidate":pair.get("nonzero_passthrough_candidate") is True,
        "luminance_windows":lum.get("state")==3,
        "fp16_writer_observed":any(s.get("role")=="native_fp16_writer_candidate" for s in color.get("observations",[])),
        "fp16_writer_compose_join":any(s.get("producer_sha256")=="d1ae1b5e2af45a024b1316508d73e05fb5e60315fa1c43516f2aee071d34ed9c" and s.get("compose_input_slot")==0 for s in color.get("compose_input_binding_leads",[])),
        "publication_binding_path":any(r.get("producer_connected") is True and bool(r.get("paths"))
            for r in (trace.get("publication_binding_paths") or {}).get("backbuffer",[])),
        "native_mrt_output_policy_observed":any("output_policy" in (s.get("raster") or {}) for s in trace.get("producer_raster_states",[])),
        "native_mrt_full_write_candidate":any((s.get("raster") or {}).get("output_policy",{}).get("native_mrt_full_write_candidate") is True for s in trace.get("producer_raster_states",[])),
        "selected_chain_present_lead":present.get("status")=="consistent_selected_chain_binding" if isinstance(present,dict) else False,
        "instrumented_present_timing":timings.get("sample_count",0)>0,
    }
    return {"schema":1,"scope":"observational_capture_coverage_only",
            "checks":rows,"missing":[k for k,v in rows.items() if not v],
            "all_listed_observations_present":all(rows.values()),
            "not_proven_by_this_capture":[
                "actual_raster_jitter_and_all_geometry","scene_encoding_and_pre_exposure",
                "pre_use_swap_chain_ownership","actual_sdk_submission",
                "native_menu_registration_and_persistence","effective_world_viewmodel_ads_fov",
                "sr_internal_resolution_and_selective_msaa","af_and_mip_policy",
                "reflex_latency_and_hdr_output","release_performance_and_rollback"],
            "final_integration_verified":False,"activation_allowed":False}

def write_integration_archive(output,result):
    """Export only named diagnostic files, not the game directory or binaries."""
    archive=integration_archive_path(output)
    if archive.exists() or archive.is_symlink():raise ValueError("integration ZIP already exists")
    coverage=integration_coverage(result)
    metadata={"schema":1,"diagnostic_only":True,"coverage":coverage,
              "observation_mode":result.get("observation_mode"),"cleanup":result.get("cleanup"),
              "analysis_error":result.get("analysis_error"),"files":{},"omitted":[]}
    total=0
    # Bounded explicit allowlist, never recurse into any directory.
    with zipfile.ZipFile(archive,"x",compression=zipfile.ZIP_DEFLATED) as z:
        for p in (output,summary_for(output),*trace_paths(output)):
            if not p.exists() and not p.is_symlink():continue
            if p.is_symlink() or not p.is_file():
                metadata["omitted"].append({"name":p.name,"reason":"not_regular_file"});continue
            with p.open("rb") as stream:raw=stream.read(16*1024*1024+1)
            if len(raw)>16*1024*1024 or total+len(raw)>64*1024*1024:
                metadata["omitted"].append({"name":p.name,"reason":"size_budget"});continue
            total+=len(raw);z.writestr(p.name,raw)
            metadata["files"][p.name]={"bytes":len(raw),"sha256":hashlib.sha256(raw).hexdigest()}
        z.writestr("integration-coverage.json",json.dumps(metadata,indent=2,allow_nan=False))
    return {"archive":str(archive),"coverage":coverage,"omitted":metadata["omitted"]}

# Two incompatible AA states, each with an independent native capture.
# Reuse guided's consent, game identity and rollback checks. Do not edit profiles.
CAMPAIGN_PHASES=(("aa-off","Off"),("txaa","TXAA"))

def campaign_paths(output):
    return [(key,label,output.with_name(output.name+"."+key+".json"))
            for key,label in CAMPAIGN_PHASES]

def compare_campaign_temporal(off,txaa):
    """Join actual camera layouts across processes, never their object IDs or ordinals."""
    def usage(a):
        t=a.get("txaa_usage")
        if t is None:return {"observed":False,"draw_modes":[],"coverage_limited":True}
        return {"observed":True,"draw_modes":t["draw_modes"],
                "coverage_limited":bool(t["budget_exhausted"] or t["registry_dropped"])}
    def groups(a):
        out={}
        deps={r["command_ordinal"]:r for r in (a.get("position_dependencies") or {}).get("samples",[])}
        for row in (a.get("camera_inventory") or {}).get("samples",[]):
            vp=row["viewport"]
            if (row["state"]!=3 or row.get("layout_kind")!=1 or vp[:2]!=[0,0] or vp[4:]!=[0,1] or
                row.get("depth_descriptor",[0,0])[:2]!=vp[2:4] or not row.get("inverse_consistent_candidate")):continue
            d=deps.get(row["command_ordinal"],{})
            if not d.get("available") or d.get("sha256")!=row["sha256"]:continue
            fields=d.get("matrix_dependency_candidates",{})
            if not fields.get("_ViewRotProjectionMatrix"):continue
            for p in row["projection_candidates"]:
                relative=p.get("rotation_projection_offset_pair")
                if not p["viewport_aspect_matches"] or not relative:continue
                # Require unique perspective orientation and invariant rotation extraction.
                if sum(bool(q.get("rotation_projection_offset_pair") and q["viewport_aspect_matches"]) for q in row["projection_candidates"])!=1:continue
                sx,sy,A,B=p["projection_coefficients"]
                if not all(math.isfinite(v) for v in (sx,sy,A,B)) or sx<=0 or sy<=0:continue
                key=(row["sha256"],row["slot"],row["offset"],row["storage"],tuple(vp),
                     p["orientation"],p["view_z_sign_candidate"],row.get("viewport_count"),
                     row.get("viewport_selection"),tuple(fields["_ViewRotProjectionMatrix"]))
                field=(row.get("full_camera_fields") or {}).get("_CameraDirection_FOVDeg",{}).get("values")
                h=math.degrees(2*math.atan(1/sx));v=math.degrees(2*math.atan(1/sy))
                declared=field[3] if field and len(field)==4 and field[3] is not None else None
                out.setdefault(key,[]).append({"ordinal":row["command_ordinal"],"interval":row["interval"],
                    "horizontal_fov_deg":h,"vertical_fov_deg":v,"camera_field_fov_deg":declared,
                    "horizontal_field_agreement":None if declared is None else abs(declared-h)<=.1,
                    "vertical_field_agreement":None if declared is None else abs(declared-v)<=.1,
                    "projection_coefficients":[sx,sy,A,B],
                    "relative_center_pixels":relative["current_minus_previous_pixels"]})
        return out
    left,right=groups(off),groups(txaa)
    joins=[]
    for k in sorted(left.keys()&right.keys()):
        # Do not compare a changed FOV/depth projection as an AA-induced jitter change.
        x,y=left[k],right[k]
        compatible=all(math.isclose(a,b,rel_tol=1e-5,abs_tol=1e-8)
                       for r in x+y for a,b in zip(r["projection_coefficients"],x[0]["projection_coefficients"]))
        def summarize(rows):
            return {"samples":rows,"max_relative_center_pixels":max(abs(v) for r in rows for v in r["relative_center_pixels"])}
        joins.append({"sha256":k[0],"viewport":list(k[4]),"orientation":k[5],
                      "viewport_count":k[7],"viewport_selection":k[8],
                      "same_projection_coefficients_candidate":compatible,
                      "off":summarize(x),"txaa":summarize(y),
                      "relative_shift_comparison_eligible":compatible,
                      "same_camera_verified":False,"effective_world_fov_verified":False,
                      "jitter_verified":False})
    u,v=usage(off),usage(txaa)
    return {"scope":"cross_process_camera_layout_and_shader_candidates",
            "off_txaa_usage":u,"txaa_txaa_usage":v,
            "txaa_only_draw_modes":sorted(set(v["draw_modes"])-set(u["draw_modes"])),
            "matched_layouts":joins,"aa_modes_verified":False,"same_scene_verified":False,
            "actual_raster_projection_verified":False,"effective_fov_verified":False,"activation_allowed":False}

def compare_campaign_publication(off,txaa):
    """Compare exact observed post-FX/Present routes, never cross-process IDs."""
    def extract(a):
        trace=a.get("pass_trace") or {}
        present=trace.get("publication_present_links") or {}
        out=[]
        if trace.get("identity_dropped")!=0 or present.get("status")!="consistent_selected_chain_binding":
            return out
        for link in present["links"]:
            seg=link["segment"];ordinal=link["producer_ordinal"]
            producers=[p for p in trace.get("producer_raster_states",[])
                       if p["segment"]==seg and p["ordinal"]==ordinal]
            blits=[b for b in trace.get("backbuffer_draws",[])
                   if b["segment"]==seg and b["ordinal"]==link["publication_ordinal"]]
            if len(producers)!=1 or len(blits)!=1:continue
            p,b=producers[0],blits[0]
            primary=next((v for v in p["outputs"] if v[0]==0),None)
            secondary=next((v for v in p["outputs"] if v[0]==1),None)
            source=next((v for v in b["inputs"] if v[0]==0),None)
            if (not primary or primary!=source or primary[4]!=link["source_samples"]
                or primary[5]!=87 or b["rtv_mask"]!=1):continue
            raster=p["raster"];final=b.get("final_blit_state") or {}
            pre=[r for r in trace.get("pre_tonemap_resolve_leads",[])
                 if r["segment"]==seg and r["producer_ordinal"]==ordinal]
            out.append({"segment":seg,"producer_ordinal":ordinal,
                "publication_ordinal":link["publication_ordinal"],
                "producer_sha256":p["sha256"],"publication_sha256":b["sha256"],
                "extent":primary[2:4],"primary_samples":primary[4],
                "secondary_descriptor":secondary[2:] if secondary else None,
                "publication_kind":link["publication_kind"],
                "producer_vertex_sha256":raster.get("vertex_sha256"),
                "publication_vertex_sha256":final.get("vertex_sha256"),
                "producer_viewport0_candidate":raster.get("viewport0_default_candidate"),
                "publication_viewport0_candidate":final.get("viewport0_default_candidate"),
                "mrt_full_write_candidate":(raster.get("output_policy") or {}).get("native_mrt_full_write_candidate"),
                "observed_fp16_resolves":[{"source_descriptor":r["source"][2:],
                     "destination_descriptor":r["destination"][2:]} for r in pre]})
        return out
    left,right=extract(off),extract(txaa)
    # Join by exact producer and extent only; compare publication shaders,
    # sample counts and viewports as observations, not as AA causality.
    pairs=[]
    for l in left:
        for r in right:
            if l["producer_sha256"]!=r["producer_sha256"] or l["extent"]!=r["extent"]:continue
            pairs.append({"off_segment":l["segment"],"txaa_segment":r["segment"],
                "same_publication_shader":l["publication_sha256"]==r["publication_sha256"],
                "same_primary_samples":l["primary_samples"]==r["primary_samples"],
                "same_secondary_descriptor":None if l["secondary_descriptor"] is None or r["secondary_descriptor"] is None
                    else l["secondary_descriptor"]==r["secondary_descriptor"],
                "same_producer_vertex_shader":None if not l["producer_vertex_sha256"] or not r["producer_vertex_sha256"]
                    else l["producer_vertex_sha256"]==r["producer_vertex_sha256"]})
    return {"scope":"cross_process_observed_publication_routes",
        "off":left,"txaa":right,"matched_extent_and_producer":pairs,
        "aa_causality_verified":False,"actual_raster_coverage_verified":False,
        "last_writer_verified":False,"primary_chain_verified":False,"activation_allowed":False}

def campaign_caller_provenance(folder,output,analysis):
    """Resolve existing guarded-process caller PCs against exact disk images."""
    result={"scope":"post_cleanup_exact_disk_caller_ranges",
            "status":"not_observed","primary_chain_verified":False,
            "pre_first_use_verified":False,"activation_allowed":False}
    startup=output.with_name(output.name+".startup.csv")
    try:
        guard=guard_identity(output.with_name(output.name+".guard.log"))
        if guard is None or not startup.is_file():
            result["status"]="guard_or_startup_missing"
            return result
        rows=read_startup_rvas(startup)
        if not rows or any(r["pid"]!=guard[0] for r in rows):
            result["status"]="guard_startup_pid_mismatch_or_empty"
            return result
        result["live_caller_ranges"]=[{"seq":r["seq"],"module":r["module"],
            "return_rva":r["return_rva"],**r["live_runtime_function"]}
            for r in rows if r.get("live_runtime_function")]
        # Reuse exact SHA pins and bounded PE/unwind parser. No code bytes
        # or callsite pattern scan, and no additional game launch.
        linkage=engine_linkage(folder,startup)
        locations=linkage["caller_locations"]
        by_seq={e["seq"]:(e,loc) for loc in locations for e in loc["events"]}
        observed={r["seq"]:r for r in rows}
        trace=(analysis.get("pass_trace") or {}).get("publication_present_links") or {}
        joins=[]
        for link in trace.get("links",[]):
            seq=link["startup_present_seq"]
            row=observed.get(seq)
            hit=by_seq.get(seq)
            if (trace.get("status")!="consistent_selected_chain_binding" or not row
                or row["event"]!="publication_present" or row["flags"]!=0
                or not row["chain_id"] or row["chain_id"]!=link["chain_id"]
                or row["module"]!=link["caller_module"] or row["return_rva"]!=link["return_rva"]
                or not hit or hit[0]!=row):
                continue
            loc=hit[1]
            ranges=loc.get("runtime_functions",[])
            joins.append({"startup_present_seq":seq,"chain_id":row["chain_id"],
                          "segment":link["segment"],"module":row["module"],
                          "return_rva":row["return_rva"],"runtime_functions":ranges,
                          "unique_executable_range_candidate":loc.get("executable") is True and len(ranges)==1,
                          "live_runtime_function":row.get("live_runtime_function"),
                          "live_disk_range_agreement":None if not row.get("live_runtime_function") or not ranges
                              else any(all(r.get(k)==v for k,v in row["live_runtime_function"].items()) for r in ranges)})
        # PID correlation is not a per-row creation timestamp or attestation.
        result.update(status="exact_disk_metadata_available",hashes=linkage["hashes"],
                      guard_pid_matches=True,process_lifetime_verified=False,
                      caller_locations=locations,publication_caller_joins=joins,
                      trace_row_count=len(rows),trace_may_be_truncated=len(rows)==64)
    except (OSError,ValueError,UnicodeError,KeyError,TypeError,OverflowError) as exc:
        result["status"]="unavailable_or_invalid"
        result["error_type"]=type(exc).__name__
    return result

def integration_campaign(folder,kit,output,frames,*,ask=input,delay=5):
    if not 1<=frames<=36000 or not 0<=delay<=60:
        raise ValueError("invalid campaign capture parameters")
    archive=integration_archive_path(output)
    phases=campaign_paths(output)
    paths=[archive,output]
    for _,_,p in phases:
        paths.extend((p,marker_for(p),txaa_marker_for(p),summary_for(p),*trace_paths(p)))
    if not output.parent.is_dir() or any(p.exists() or p.is_symlink() or len(str(p))>=1024 for p in paths):
        raise ValueError("campaign report paths already exist or are invalid")
    require_closed()
    print("One campaign, two native AA modes. Note your original AA setting. Use the same save, route and resolution.",flush=True)
    print("No profile editing or feature activation. Each phase restores temporary DLLs before the next.",flush=True)
    result={"diagnostic_only":True,"phases":[],"cleanup":"not_attempted","complete":False,
            "aa_modes_verified":False,"original_aa_restored_verified":False,"activation_allowed":False}
    analyzed={}
    for key,label,p in phases:
        row={"id":key,"requested_aa":label,"status":"not_started","aa_verified":False}
        result["phases"].append(row)
        try:
            if ask(f"Start phase {key} (set AA={label} in game)? [y/N] ").strip().lower()!="y":
                row["status"]="skipped";break
            result["cleanup"]="unknown"
            run=guided(folder,kit,p,frames,ask=ask,publication_trace=True,
                       native_temporal_samples=True,delay=delay,phase=label)
            row.update(status="cancelled" if run.get("cancelled") else "collected",
                       cleanup=run.get("cleanup","not_attempted"),
                       coverage=integration_coverage(run),report_exists=run.get("report_exists",False),
                       interrupted=bool(run.get("interrupted")),analysis_error=run.get("analysis_error"),
                       log_inventory_final=run.get("log_inventory_final",False))
            result["cleanup"]=row["cleanup"]
            if run.get("cancelled"):break
            if run.get("retained"):result["retained"]=run["retained"]
            if row["interrupted"]:result["interrupted"]=True
            if row["cleanup"]!="complete" or not row["log_inventory_final"] or row["interrupted"]:
                row["status"]="incomplete";break
            if not row["report_exists"] or row["analysis_error"] or not row["coverage"]["checks"]["parsed_report"]:
                row["status"]="missing_or_invalid_report";break
            analyzed[key]=run["analysis"]
            require_closed()
            row["engine_caller_provenance"]=campaign_caller_provenance(folder,p,run["analysis"])
        except (KeyboardInterrupt,EOFError):
            row["status"]="interrupted";result["interrupted"]=True;break
        except (OSError,ValueError,subprocess.SubprocessError) as exc:
            row["status"]="failed";row["error"]=str(exc)
            if result["cleanup"]=="unknown":
                print("Cleanup not verified. Close the game and use the explicit uninstall command if needed.",file=sys.stderr,flush=True)
            break
    result["complete"]=len(result["phases"])==len(phases) and all(r["status"]=="collected" for r in result["phases"])
    if result["complete"]:
        result["temporal_comparison"]=compare_campaign_temporal(analyzed["aa-off"],analyzed["txaa"])
        result["publication_comparison"]=compare_campaign_publication(analyzed["aa-off"],analyzed["txaa"])
    # A requested AA mode is not proof of its actual runtime state.
    print("Restore your original AA setting in the native menu after the campaign. No automatic profile modification.",flush=True)
    result["integration_bundle"]=write_campaign_archive(output,result)
    return result

def write_campaign_archive(output,result):
    archive=integration_archive_path(output)
    meta={"schema":2,"diagnostic_only":True,"activation_allowed":False,
          "complete":result["complete"],"cleanup":result["cleanup"],"aa_modes_verified":False,
          "original_aa_restored_verified":False,"phases":result["phases"],"files":{},"omitted":[],
          "temporal_comparison":result.get("temporal_comparison"),
          "publication_comparison":result.get("publication_comparison")}
    total=0
    by_id={r["id"]:r for r in result["phases"]}
    with zipfile.ZipFile(archive,"x",compression=zipfile.ZIP_DEFLATED) as z:
        for key,_,p in campaign_paths(output):
            if key not in by_id or by_id[key]["status"] in ("not_started","skipped","cancelled"):continue
            for f in (p,summary_for(p),*trace_paths(p)):
                if not f.exists() and not f.is_symlink():continue
                name=key+"/"+f.name
                if f.is_symlink() or not f.is_file():
                    meta["omitted"].append({"name":name,"reason":"not_regular_file"});continue
                with f.open("rb") as stream:raw=stream.read(16*1024*1024+1)
                if len(raw)>16*1024*1024 or total+len(raw)>64*1024*1024:
                    meta["omitted"].append({"name":name,"reason":"size_budget"});continue
                total+=len(raw);z.writestr(name,raw)
                meta["files"][name]={"bytes":len(raw),"sha256":hashlib.sha256(raw).hexdigest()}
        z.writestr("integration-coverage.json",json.dumps(meta,indent=2,allow_nan=False))
    return {"archive":str(archive),"complete":result["complete"],"omitted":meta["omitted"]}

def read_fps_mode(path):
    # The full config is generated by settings/; this launcher consumes only
    # the FPS opt-in. Other preferences never enable engine features here.
    with path.open('rb') as stream:
        raw=stream.read(16385)
    if len(raw)>16384:raise ValueError('settings too large')
    seen=set();fps='off'
    for line in raw.decode('utf-8').splitlines():
        if not line.strip() or line.lstrip().startswith('#'):continue
        key,sep,value=line.partition('=');key=key.strip();value=value.strip()
        if not sep or not key or not value or key in seen:raise ValueError('invalid/duplicate setting: '+key)
        seen.add(key)
        if key=='fps_overlay':
            if value not in ('off','on','fps','fps_latency'):raise ValueError('invalid fps_overlay')
            fps=value
    return fps

def read_fps_setting(path):
    return read_fps_mode(path)!='off'

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("action",choices=["check","install","run","uninstall","trigger","guided"])
    p.add_argument("bin",type=Path)
    p.add_argument("--confirm-experimental",action="store_true")
    p.add_argument("--report",type=Path)
    p.add_argument("--frames",type=int,default=18000)
    p.add_argument("--constants",action="store_true")
    p.add_argument("--manual",action="store_true")
    p.add_argument("--delay-seconds",type=int,default=0,help="run: delay after launch (0..900); guided: delay after Enter (0..60), no startup-only mode")
    p.add_argument("--fps",action="store_true",help="opt-in FPS + frame time during diagnostic launch")
    p.add_argument("--fps-only",action="store_true",help="opt-in FPS without milliseconds")
    p.add_argument("--publication-trace",action="store_true",help="guided read-only observation of exact publication shaders; no profile changes")
    p.add_argument("--native-temporal-samples",action="store_true",help="with publication trace: one bounded native-size surface readback; no DLSS or game resource writes")
    p.add_argument("--integration-bundle",action="store_true",help="guided AA off/TXAA native campaign and one ZIP; no feature activation")
    p.add_argument("--startup-identity",action="store_true",help="guided bounded creation/Present identities; no frame capture or profile changes")
    p.add_argument("--txaa-provenance",action="store_true",help="with startup identity: bounded TXAA shader call stack metadata")
    p.add_argument("--settings",type=Path,help="read fps_overlay opt-in from Enhanced.cfg; other settings are not applied")
    args=p.parse_args()
    if args.integration_bundle:
        if args.action!="guided" or args.startup_identity or args.manual or args.txaa_provenance:
            p.error("--integration-bundle requires guided native observation")
        args.publication_trace=True
        args.native_temporal_samples=True
    if args.delay_seconds and (args.action not in ("run","guided") or args.startup_identity or args.manual):
        p.error("--delay-seconds requires run or guided frame capture without --manual")
    if args.action=="guided" and not 0<=args.delay_seconds<=60:p.error("guided delay must be 0..60 seconds")
    if args.txaa_provenance and not args.startup_identity:p.error("--txaa-provenance requires --startup-identity")
    if args.publication_trace and args.action!='guided':p.error('--publication-trace requires guided')
    if args.native_temporal_samples and (not args.publication_trace or args.fps or args.fps_only or args.settings is not None):p.error('--native-temporal-samples requires publication trace without FPS overlay/settings')
    if args.startup_identity and (args.action!='guided' or args.publication_trace or args.fps or args.fps_only or args.settings is not None):
        p.error('--startup-identity requires guided without other observation modes or FPS')
    if (args.fps or args.fps_only or args.settings is not None) and args.action not in ("guided","run"):p.error("--fps/--settings require guided or run")
    if args.fps and args.fps_only:p.error("--fps and --fps-only are mutually exclusive")
    configured_fps=read_fps_mode(args.settings) if args.settings is not None else "off"
    if args.fps_only:os.environ["FC4_ENHANCED_FPS"]="2"
    elif args.fps:os.environ["FC4_ENHANCED_FPS"]="1"
    elif configured_fps=="on":os.environ["FC4_ENHANCED_FPS"]="1"
    elif configured_fps in ("fps","fps_latency"):
        os.environ["FC4_ENHANCED_FPS"]="2"
        if configured_fps=="fps_latency":print("Reflex PC latency is not available in this diagnostic; FPS only.")
    else:os.environ.pop("FC4_ENHANCED_FPS",None)
    if args.action=="trigger":
        print(json.dumps(trigger(args.bin.resolve()),indent=2));return
    folder=args.bin.resolve(strict=True)
    if args.action=="check":
        print(json.dumps(inventory(folder),indent=2));return
    if os.name!="nt" or not args.confirm_experimental:
        p.error("Windows only; explicit --confirm-experimental required")
    require_closed()
    if args.action=="install":
        result={"installed":install(folder,Path(__file__).resolve().parent),"diagnostic_only":True}
    elif args.action=="uninstall":
        result=uninstall(folder)
    else:
        output=(args.report or (Path.cwd()/("fc4-report-"+uuid.uuid4().hex+".json"))).resolve()
        if args.action=="guided":
            if args.integration_bundle and (integration_archive_path(output).exists() or integration_archive_path(output).is_symlink()):
                raise ValueError("integration ZIP already exists")
            if args.integration_bundle:
                result=integration_campaign(folder,Path(__file__).resolve().parent,output,args.frames,delay=args.delay_seconds or 5)
            else:
                result=guided(folder,Path(__file__).resolve().parent,output,args.frames,publication_trace=args.publication_trace,startup_identity=args.startup_identity,txaa_provenance=args.txaa_provenance,native_temporal_samples=args.native_temporal_samples,delay=args.delay_seconds)
        else:
            result=launch(folder,output,args.frames,args.constants,args.manual,args.delay_seconds)
    print(json.dumps(result,indent=2))
    if result.get("retained") or result.get("interrupted") or (args.integration_bundle and not result.get("complete")):
        sys.exit(2)

if __name__=="__main__":
    try:
        main()
    except (OSError,ValueError,KeyError,subprocess.SubprocessError) as e:
        print(f"Diagnostic stopped: {e}",file=sys.stderr)
        sys.exit(1)
