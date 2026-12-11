"""Opt-in private DLAA functional trial, not a release or diagnostic capture.
Uses only an authorized local build/SDK. Never changes original game files,
profile, or launcher; never overwrites a DLL or kills a process.
"""
import argparse
from datetime import datetime, timezone
import xml.etree.ElementTree as ET
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import subprocess
import sys
import uuid
from diagnostic_session import NAMES, exclusive_write, matching_names, require_closed
from game_preflight import inventory, REQUIRED
from stage_private_runtime import regular, directory

RECEIPT = "FC4Enhanced-private-trial-receipt.json"
CONFLICTS = {n.casefold() for n in NAMES} | {
    RECEIPT.casefold(), "fc4enhanced-diagnostic-receipt.json", "dxgi.dll",
    "dinput8.dll", "winmm.dll", "version.dll", "nvngx_dlss.dll",
    "sl.interposer.dll", "sl.common.dll", "sl.dlss.dll"
}
SDK_BLOB = "23c4672e4a31ef303e8f98ff4f0d146bd1718ccf"
MINHOOK_PIN = "c3fcafdc10146beb5919319d0683e44e3c30d537"
STREAMLINE_PIN = "625db07d4bca5abc67d781c42af7e7fb0761f1b6"
# Exact checked aggregate executions; not an SDK or gameplay attestation.
PROTOTYPE_CHECKS = ["native_geometry_warmup_test","warp_hooks_test","warp_hooks_test dxgi-pixels","warp_frame_surface_probe_test","dunia_constants_test","d3d11_motion_decode_test","warp_constant_capture_test","d3d11_frame_test","d3d11_snapshot_test"]

def digest(path):
    info = regular(path)
    if not 0 < info.st_size <= 256 * 1024 * 1024:
        raise ValueError("invalid file size: " + path.name)
    h = hashlib.sha256()
    with path.open('rb') as src:
        for chunk in iter(lambda: src.read(1024*1024), b''):
            h.update(chunk)
    return h.hexdigest()

def load_build_receipt(build, payload, expected_commit, *, permissive_diagnostic=False):
    p = build/'private-build-receipt.json'
    if regular(p).st_size > 8192:
        raise ValueError('invalid private build receipt size')
    r = json.loads(p.read_text(encoding='utf-8-sig'))  # PowerShell 5.1 BOM
    if (not isinstance(r, dict) or r.get('schema') != 1 or
        r.get('scope') != 'private compilation only' or
        not re.fullmatch(r'[0-9a-f]{40}', expected_commit) or r.get('source_commit') != expected_commit or
        r.get('minhook_commit') != MINHOOK_PIN or r.get('streamline_headers_commit') != STREAMLINE_PIN or
        r.get('configuration') != 'Release x64' or r.get('compiled') is not True or
        r.get('game_verified') is not False or r.get('deployable') is not False or
        r.get('permissive_diagnostic',False) is not permissive_diagnostic):
        raise ValueError('private build receipt does not match current source/pins; build a fresh private kit')
    checks = r.get('prototype_checks', [])
    if checks != (PROTOTYPE_CHECKS if permissive_diagnostic else []):
        raise ValueError('private targeted fixture list missing or mismatched; build a fresh private kit')
    rows = r.get('files')
    if not isinstance(rows, list) or len(rows) != len(NAMES):
        raise ValueError('invalid private build file list')
    hashes = {}
    for row in rows:
        if not isinstance(row, dict): raise ValueError('invalid private build row')
        n, size, sha = row.get('name'), row.get('bytes'), row.get('sha256')
        if (not isinstance(n, str) or n not in NAMES or n in hashes or
            type(size) is not int or not 0 < size <= 256*1024*1024 or
            not isinstance(sha, str) or not re.fullmatch(r'[0-9a-f]{64}', sha)):
            raise ValueError('invalid private build file identity')
        if regular(payload/n).st_size != size or digest(payload/n) != sha:
            raise ValueError('private build receipt mismatch: '+n)
        hashes[n] = sha
    return hashes

def current_source_commit():
    root = Path(__file__).resolve().parent.parent
    def git(*args):
        return subprocess.run(['git','-C',str(root),*args],capture_output=True,text=True,check=True,timeout=30).stdout.strip()
    head = git('rev-parse','HEAD')
    if git('status','--porcelain','--untracked-files=no'):
        raise ValueError('tracked source modified; use a clean checkout')
    return head

def uninstall(folder):
    p = folder / RECEIPT
    if regular(p).st_size > 4096:
        raise ValueError("invalid private trial receipt")
    r = json.loads(p.read_text(encoding="utf-8"))
    hashes = r.get("files", {})
    if r.get("schema") != 1 or r.get("private_trial") is not True or set(hashes) != set(NAMES):
        raise ValueError("invalid private trial receipt")
    if not all(isinstance(h, str) and re.fullmatch(r"[0-9a-f]{64}", h) for h in hashes.values()):
        raise ValueError("invalid receipt hash")
    removed, retained = [], []
    for name in reversed(NAMES):
        q = folder / name
        if not q.exists() and not q.is_symlink():
            continue
        try:
            if digest(q) == hashes[name]:
                q.unlink()
                removed.append(name)
            else:
                retained.append(name)
        except (OSError, ValueError):
            retained.append(name)
    if not retained:
        p.unlink()
    return {"removed": removed, "retained": retained}

def install(folder, payload, check=inventory, *, expected_hashes=None):
    if matching_names(folder) & CONFLICTS:
        raise ValueError("existing proxy, mod or receipt; nothing overwritten")
    if not check(folder)["static_checks_pass"]:
        raise ValueError("exact game-build or static import check failed")
    hashes = {n: digest(payload/n) for n in NAMES}
    if expected_hashes is not None and hashes != expected_hashes:
        raise ValueError('private DLL set changed since build verification')
    exclusive_write(folder/RECEIPT, json.dumps({
        "schema": 1, "private_trial": True, "files": hashes
    }, indent=2).encode())
    try:
        for name in NAMES:
            data = (payload/name).read_bytes()
            if hashlib.sha256(data).hexdigest() != hashes[name]:
                raise ValueError("private build file changed")
            exclusive_write(folder/name, data)
    except BaseException:
        # Keep the receipt for interrupted/partial writes. Never remove
        # changed or foreign files automatically.
        raise
    return hashes

def sdk_runtime(build):
    cache = build/"CMakeCache.txt"
    if regular(cache).st_size > 1024*1024:
        raise ValueError("invalid CMake cache")
    matches = [s.split("=", 1)[1] for s in cache.read_text(encoding="utf-8").splitlines()
               if s.startswith("FC4_NGX_SDK_ROOT:PATH=")]
    if len(matches) != 1:
        raise ValueError("missing SDK path in private build cache")
    runtime = directory(Path(matches[0])/"lib/Windows_x86_64/rel")
    dll = runtime/"nvngx_dlss.dll"
    regular(dll)
    result = subprocess.run(["git","hash-object","--no-filters",str(dll)],
                            capture_output=True,text=True,check=True,timeout=60)
    if result.stdout.strip() != SDK_BLOB:
        raise ValueError("NGX runtime blob mismatch")
    return runtime

def trial_env(runtime, data, guid, trace, evaluation_only=False, viewport_trial=False, coverage_only=False, jitter_only=False, permissive_diagnostic=False):
    if sum(map(bool,(evaluation_only,viewport_trial,coverage_only,jitter_only,permissive_diagnostic)))>1:
        raise ValueError('experimental modes are mutually exclusive')
    # No inherited FC4 diagnostic/preview/FPS configuration.
    env = {k:v for k,v in os.environ.items() if not k.upper().startswith("FC4_ENHANCED_")}
    env.update(
        FC4_ENHANCED_NGX_AUTO_DISCOVERY="1", FC4_ENHANCED_NATIVE_UPLOAD_MIRROR="1",
        FC4_ENHANCED_NGX_AUTO_ATTACH="1", FC4_ENHANCED_NGX_ARCHIVED_TRIAL="1",
        FC4_ENHANCED_NGX_SERIAL_RENDER_TRIAL="1",
        FC4_ENHANCED_NGX_RUNTIME=str(runtime), FC4_ENHANCED_NGX_DATA=str(data),
        FC4_ENHANCED_NGX_PROJECT_GUID=str(guid), FC4_ENHANCED_TRACE=str(trace))
    if evaluation_only:
        env['FC4_ENHANCED_NGX_EVALUATION_ONLY']='1'
    if viewport_trial:
        env['FC4_ENHANCED_NGX_VIEWPORT_TRIAL']='1'
    if coverage_only:
        env['FC4_ENHANCED_NGX_COVERAGE_ONLY']='1'
    if jitter_only:
        env['FC4_ENHANCED_NGX_JITTER_ONLY']='1'
    if permissive_diagnostic:
        env['FC4_ENHANCED_NGX_PERMISSIVE_DIAGNOSTIC']='1'
    return env

# Local Windows Application Error 1000 is independent of the launcher's
# exit status. Read only the trial time window and retain no event paths,
# messages, machine names or unrelated application details in the report.
def classify_application_errors(xml_text):
    try:
        root = ET.fromstring(xml_text)
        if root.tag != 'Events' or len(root) > 256:
            raise ValueError('invalid or truncated event query')
        ns = {'e': 'http://schemas.microsoft.com/win/2004/08/events/event'}
        count = 0
        crash_details = []
        for event in root:
            if event.tag != '{'+ns['e']+'}Event':
                raise ValueError('unexpected event element')
            data = event.findall('e:EventData/e:Data', ns)
            fields = {d.get('Name'): d.text or '' for d in data if d.get('Name')}
            # Windows 10/11 uses named fields. Unknown layout cannot
            # establish a clear result; older unnamed schemas fail closed.
            name = fields.get('AppName')
            if not name:
                raise ValueError('unknown application error schema')
            if name.casefold() == 'farcry4.exe':
                count += 1
                # Keep only bounded module basenames and hexadecimal codes,
                # never paths, event messages, user data or other processes.
                detail = {}
                module = fields.get('ModuleName', '')
                if re.fullmatch(r'[A-Za-z0-9_.-]{1,128}', module):
                    detail['module'] = module
                for key, name in (('ExceptionCode','exception_code'),('FaultingOffset','fault_offset')):
                    value = fields.get(key, '')
                    if re.fullmatch(r'(?:0[xX])?[0-9A-Fa-f]{1,16}', value):
                        detail[name] = value.lower()
                if detail and len(crash_details) < 8:
                    crash_details.append(detail)
        result = {'status': 'game_crash_event' if count else 'no_matching_event',
                  'matching_events': count}
        if crash_details:
            result['details'] = crash_details
        return result
    except (ET.ParseError, ValueError):
        return {'status': 'unavailable', 'matching_events': None}

def application_crash_check(start, end):
    unavailable = {'status': 'unavailable', 'matching_events': None}
    if os.name != 'nt' or start is None or end is None or end < start:
        return unavailable
    # Fixed script; timestamps are generated internally, passed as data.
    # Query failure, overflow or unexpected XML is not a clean session.
    script = r"""
$ErrorActionPreference = 'Stop'
$start = [DateTimeOffset]::Parse($env:FC4_EVENT_START).LocalDateTime
$end = [DateTimeOffset]::Parse($env:FC4_EVENT_END).LocalDateTime
try {
    $events = @(Get-WinEvent -FilterHashtable @{LogName='Application'; ProviderName='Application Error'; Id=1000; StartTime=$start; EndTime=$end} -MaxEvents 257 -ErrorAction Stop)
} catch {
    if ($_.FullyQualifiedErrorId -like 'NoMatchingEventsFound,*') { $events = @() }
    else { throw }
}
if ($events.Count -gt 256) { throw 'Too many application error events' }
[Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false)
[Console]::Write('<Events>')
foreach ($event in $events) { [Console]::Write($event.ToXml()) }
[Console]::Write('</Events>')
"""
    env = os.environ.copy()
    env.update(FC4_EVENT_START=start.isoformat(), FC4_EVENT_END=end.isoformat())
    try:
        # Use the Windows inbox executable, not an arbitrary PATH match.
        exe = Path(os.environ['SystemRoot'])/'System32/WindowsPowerShell/v1.0/powershell.exe'
        result = subprocess.run([str(exe), '-NoProfile', '-NonInteractive', '-Command', script],
                                env=env, capture_output=True, timeout=20, check=True)
        if len(result.stdout) > 2*1024*1024:
            return unavailable
        return classify_application_errors(result.stdout.decode('utf-8'))
    except (KeyError, OSError, UnicodeError, subprocess.SubprocessError):
        return unavailable

def summarize_trial_progress(lines):
    """Observed counters only: no visual, coverage or release attestation."""
    if not isinstance(lines,list):
        return {"status":"unavailable"}
    samples = {}
    for line in lines:
        if not isinstance(line,str) or len(line)>3072 or not re.fullmatch(r'sample=\d+(?: [a-z_]+=\d+)+',line):
            continue
        fields = [part.split("=",1) for part in line.split()]
        if any(len(value)>20 for _,value in fields):
            continue
        values = {key:int(value) for key,value in fields}
        if len(values)!=len(fields) or "present" not in values or any(value>2**64-1 for value in values.values()):
            continue
        sample = values["sample"]
        if sample in samples:
            return {"status":"ambiguous_duplicate_sample"}
        samples[sample] = values
    if not samples:
        return {"status":"unavailable"}
    ordered = [samples[key] for key in sorted(samples)]
    latest = ordered[-1]
    result = {"status":"sampled","sample":latest["sample"],"present":latest["present"],
              "totals":{key:value for key,value in latest.items() if key!="sample"}}
    # Do not compare disjoint retained ring slots or counter resets.
    if len(ordered)>1:
        prev = ordered[-2]
        if (latest["sample"]==prev["sample"]+1 and latest["present"]-prev["present"]==60
            and latest.keys()==prev.keys() and all(latest[key]>=prev[key] for key in latest)):
            result["recent_60_present_delta"]={key:latest[key]-prev[key] for key in latest if key!="sample"}
    # These are ordered prerequisites/witnesses in the projection trial.
    # Missing counters (old log versions) are unknown, never zero.
    stages = ("publication_ready","depth_selected","preflight_ok","preflight_ready",
              "jitter_ok","seal_ok","depth_route","motion_captured","copy_joined",
              "compose_attempt","compose_ok","present_join","diagnostic_seal","diagnostic_compose","diagnostic_present")
    result["observed_stage_counts"]={key:latest[key] for key in stages if key in latest}
    result["unobserved_stages"]=[key for key in stages if key in latest and latest[key]==0]
    for name,keys in (
        ("material_candidate_refusals",("material_viewport","material_reflect","material_camera",
                                         "material_slots","material_link","material_raster")),
        ("binding_refusals",("bind_viewport","bind_source","bind_depth_class","bind_material","bind_pixel","bind_late")),
        ("vertex_refusals",("vs_null","vs_unknown","vs_layout","vs_analysis","vs_projection","vs_extra_rows"))):
        result[name]=dict(sorted(((key,latest[key]) for key in keys if key in latest and latest[key]>0),
                                 key=lambda item:(-item[1],item[0])))
    return result

# Private exact original camera words, not a functional validation.
_CAMERA_PAIR_GROUPS={88:16,104:16,120:16,140:16,176:16,192:16,208:6,32:3,36:3}
_WATER_VS="131e8014d9cadc879a8360604a022d6f3ff441398b16f7c5ce7c4120bf49073c"
_WATER_PS="89dc982887cfe6bb1f73fef0e83fcbbc8316cd425065619e2b138c87db881ba0"


def parse_camera_pair(lines):
    if lines is None:
        return {"status":"unavailable","activation_allowed":False}
    def invalid():
        return {"status":"incomplete_or_invalid","activation_allowed":False}
    if not isinstance(lines,list) or len(lines)!=21:
        return invalid()
    labels=[]
    identity=None
    for line in lines:
        m=re.fullmatch(r"(.+) pid=(\d{1,10}) tid=(\d{1,10}) value=0x00000000",line) if isinstance(line,str) and len(line)<=255 else None
        if not m or not all(0<int(x)<=0xffffffff for x in m.groups()[1:]):
            return invalid()
        if identity is None:
            identity=m.groups()[1:]
        elif identity!=m.groups()[1:]:
            return invalid()
        labels.append(m.group(1))
    header=re.fullmatch(r"pair interval=(\d{1,20}) reference_ordinal=(\d{1,20}) candidate_ordinal=(\d{1,20}) upload=(\d{1,20}) width=(\d{1,5}) height=(\d{1,5})",labels[0])
    ref=re.fullmatch(r"reference_vs_([0-9a-f]{64})_ps_([0-9a-f]{64}|)",labels[1])
    if not header or not ref or labels[2]!=f"candidate_vs_{_WATER_VS}_ps_{_WATER_PS}":
        return invalid()
    interval,reference,candidate,upload,width,height=map(int,header.groups())
    if not all(0<x<=2**64-1 for x in (interval,reference,candidate,upload)) or reference>=candidate or not (1<=width<=16384 and 1<=height<=16384):
        return invalid()
    values={"reference":{},"candidate":{}}
    index=3
    for side in values:
        for offset,count in _CAMERA_PAIR_GROUPS.items():
            m=re.fullmatch(rf"{side}_{offset}((?:_[0-9a-f]{{8}}){{{count}}})",labels[index])
            if not m:
                return invalid()
            values[side][str(offset)]=m.group(1)[1:].split("_")
            index+=1
    return {"status":"captured","interval":interval,"reference_ordinal":reference,
        "candidate_ordinal":candidate,"candidate_upload":upload,"width":width,"height":height,
        "reference_vs":ref.group(1),"reference_ps":ref.group(2),"candidate_vs":_WATER_VS,
        "candidate_ps":_WATER_PS,"encoding":"ieee754_binary32_hex_words",
        "reference_kind":"first_accepted_raster_witness_not_necessarily_temporal_camera",
        "words":values,"activation_allowed":False}


def parse_patch_audit(lines):
    # Actual fresh CPU mirror versus the scratch payload; never a GPU
    # readback or attestation of the game's own jittered camera.
    result={"status":"unavailable","samples":[],"gpu_verified":False,"activation_allowed":False}
    if lines is None:
        return result
    result["status"]="incomplete_or_invalid"
    if not isinstance(lines,list) or not 1<=len(lines)<=2:
        return result
    samples=[];modes=set();identity=None
    for line in lines:
        m=re.fullmatch(r"patch mode=(preflight|submitted) interval=(\d{1,20}) ordinal=(\d{1,20}) epoch=(\d{1,20}) mask=([0-9a-f]{8}(?:,[0-9a-f]{8}){7}) pid=(\d{1,10}) tid=(\d{1,10}) value=0x00000000",line) if isinstance(line,str) and len(line)<=255 else None
        if not m:
            return result
        mode,interval,ordinal,epoch,mask,pid,tid=m.groups()
        if mode in modes or not all(0<int(x)<=2**64-1 for x in (interval,ordinal,epoch)) or not all(0<int(x)<=0xffffffff for x in (pid,tid)):
            return result
        if identity is not None and identity!=(pid,tid):
            return result
        identity=(pid,tid);modes.add(mode)
        changed=[i*32+j for i,x in enumerate(mask.split(",")) for j in range(32) if int(x,16)&(1<<j)]
        allowed=set(range(176,184))|{212,213}
        if any(i not in allowed for i in changed):
            return result
        samples.append({"mode":mode,"interval":int(interval),"ordinal":int(ordinal),"epoch":int(epoch),
                        "changed_word_indices":changed,"unchanged_word_count":240-len(changed),
                        "nonzero_patch":bool(changed)})
    result.update(status="cpu_upload_invariance_observed",samples=samples,
                  process_id=int(identity[0]),thread_id=int(identity[1]))
    return result


def parse_callback_timing(lines):
    # Optional performance observation, never a qualification gate.
    result={"status":"unavailable","snapshots":[],"gpu_time_verified":False,
            "includes_native_draw_on_submission":True,"sample_stride":128}
    if lines is None:
        return result
    result["status"]="invalid_or_incomplete"
    if not isinstance(lines,list) or not 2<=len(lines)<=16 or len(lines)%2:
        return result
    rows=[];identity=None;previous={};groups={}
    pattern=r"callback phase=(preflight|submit) present=(\d{1,4}) hz=(\d{1,20}) calls=(\d{1,20}) samples=(\d{1,20}) rejected=(\d{1,20}) invalid=(\d{1,20}) ticks=(\d{1,20}) peak=(\d{1,20}) pid=(\d{1,10}) tid=(\d{1,10}) value=0x00000000"
    for line in lines:
        m=re.fullmatch(pattern,line) if isinstance(line,str) and len(line)<256 else None
        if not m:return result
        phase,*numbers=m.groups()
        present,hz,calls,samples,rejected,invalid,ticks,peak,pid,tid=map(int,numbers)
        if (not 600<=present<=4800 or present%600 or not 0<hz<=2**63-1 or
            not 0<pid<=0xffffffff or not 0<tid<=0xffffffff or
            max(calls,samples,rejected,invalid,ticks,peak)>2**64-1 or
            samples+invalid!=calls//128 or rejected>samples or peak>ticks or
            (not samples and (ticks or peak)) or (samples and ticks>samples*peak)):
            return result
        if identity is not None and identity!=(hz,pid,tid):return result
        identity=(hz,pid,tid)
        current=(present,calls,samples,rejected,invalid,ticks,peak)
        before=previous.get(phase)
        if before:
            if present<=before[0] or any(x<y for x,y in zip(current[1:],before[1:])):
                return result
            added=samples-before[2]
            elapsed=ticks-before[5]
            if rejected-before[3]>added or elapsed>added*peak or (peak>before[6] and (not added or elapsed<peak)):
                return result
        previous[phase]=current
        groups.setdefault(present,set()).add(phase)
        rows.append({"phase":phase,"present":present,"calls":calls,"samples":samples,
            "sampled_rejected":rejected,"invalid_samples":invalid,
            "mean_sample_us":round(ticks*1e6/hz/samples,3) if samples else None,
            "peak_sample_us":round(peak*1e6/hz,3) if samples else None})
    if any(v!={"preflight","submit"} for v in groups.values()) or sorted(groups)!=list(range(600,max(groups)+1,600)):
        return result
    result.update(status="sampled_cpu_callback_wall_time",snapshots=rows)
    return result


def observer_aggregate_status(lines, capacity, raster=False, census=False, structural=False):
    """Check snapshot accounting and framing, not shader admission or draw coverage."""
    bad = {"status":"invalid_or_incomplete"}
    if lines is None:
        return {"status":"unavailable"}
    if not isinstance(lines,list) or not 1<=len(lines)<=capacity+1:
        return bad
    header=re.fullmatch(r"present=(\d{1,20}) total=(\d{1,20}) overflow=(\d{1,20})( disposition=1| structural=1)?",lines[0]) if isinstance(lines[0],str) else None
    if not header:
        return bad
    present,total,overflow=map(int,header.groups()[:3])
    disposition=header.group(4)==" disposition=1"
    survey=header.group(4)==" structural=1"
    if (disposition and not census) or survey!=structural or (survey and not raster):
        return bad
    if not present or max(present,total,overflow)>2**64-1:
        return bad
    identity=r"(?:[0-9a-f]{64})?"
    if raster:
        pattern=rf"vs={identity} ps={identity} stage=(\d{{1,2}}) count=(\d{{1,20}}) state=([0-9,]+)" + "".join(rf" slot{i}=([0-9,]+)" for i in range(9))
    else:
        pattern=rf"vs={identity} ps={identity} class=\d{{1,10}} vertexReason=\d{{1,10}} vertexReasonName=[a-z_]+ depthOnly=[01] material=[01] materialReason=\d{{1,10}} materialRefusal=[A-Za-z]+ hr=0x[0-9a-f]{{8}} stage=(\d{{1,2}}) reason=[a-z_]+ count=(\d{{1,20}})"
    counts={};seen=set();accounted=0
    for line in lines[1:]:
        m=re.fullmatch(pattern,line) if isinstance(line,str) and len(line)<(2048 if raster else 384) else None
        if not m:
            return bad
        stage,count=map(int,m.groups()[:2])
        stage_valid=(stage==0 or (1<=stage//8<=7 and stage%8<=5)) if survey else (5<=stage<=15 if disposition else stage<=7)
        if count<=0 or count>2**64-1 or not stage_valid:
            return bad
        if raster:
            for i,words in enumerate(m.groups()[2:]):
                values=words.split(",")
                if len(values)!=(15 if i==0 else 12) or any(not re.fullmatch(r"\d{1,10}",v) or int(v)>0xffffffff for v in values):
                    return bad
        key=re.sub(r" count=\d+","",line,count=1)
        if key in seen:
            return bad
        seen.add(key);accounted+=count
        counts[str(stage)]=counts.get(str(stage),0)+count
    if accounted+overflow!=total:
        return bad
    return {"status":"overflow" if overflow else "accounted_snapshot",
            "present":present,"total":total,"overflow":overflow,"entries":len(seen),
            "stage_counts":counts,"terminal_dispositions":disposition,"activation_allowed":False}


def structural_survey_status(lines):
    """Independent structural metadata, not actual refusal or coverage."""
    status=observer_aggregate_status(lines,512,raster=True,structural=True)
    if status["status"] not in ("accounted_snapshot","overflow"):
        return status
    raster_names=("opaque","vs_unknown","vs_candidate","gs_unknown","gs_candidate",
                  "incomplete_tessellation","ds_unknown","ds_candidate")
    pixel_names=("absent","unknown","coverage","material","motion","other")
    totals={}
    selected={}
    for line in lines[1:]:
        fields=dict(part.split("=",1) for part in line.split())
        code=int(fields["stage"])
        if code==0:
            continue
        r,p=divmod(code,8)
        if r not in (1,3,5,6) and p not in (1,5):
            continue
        key=(raster_names[r],pixel_names[p],fields["vs"],fields["ps"])
        count=int(fields["count"])
        totals[key]=totals.get(key,0)+count
        if fields["state"].split(",")[0]=="1":
            selected[key]=selected.get(key,0)+count
    def top(counts):
        return [{"raster_class":k[0],"pixel_class":k[1],"vs":k[2],"ps":k[3],"draws":n}
                for k,n in sorted(counts.items(),key=lambda item:(-item[1],item[0]))[:3]]
    return {**status,"top3_unproven_observed_pairs":top(totals),
            "top3_unproven_selected_pairs":top(selected),
            "ranking_complete":False,"full_draw_admission_evaluated":False}


def observer_census_status(logs):
    result={name:observer_aggregate_status(logs.get(name),512,raster,name=="trial.ngx-pairs.log")
            for name,raster in (("trial.ngx-refusals.log",False),("trial.ngx-raster.log",True),("trial.ngx-pairs.log",True))}
    snapshots=list(result.values())
    status="incomplete_or_invalid"
    if all(row["status"] in ("accounted_snapshot","overflow") for row in snapshots):
        if len({row["present"] for row in snapshots})!=1:
            status="inconsistent_snapshots"
        elif any(row["overflow"] for row in snapshots):
            status="overflow"
        else:
            status="accounted_snapshots"
    pair=result['trial.ngx-pairs.log']
    names={5:'not_reached',6:'preflight_accepted',7:'opaque_count',8:'exempt_nonwriter',9:'rejected',
           10:'no_primary_depth',11:'other_depth',12:'pipeline_blocked',13:'no_scene_extent',14:'outside_projection',15:'diagnostic_submitted'}
    terminal=pair.get('terminal_dispositions',False)
    dispositions={names[int(k)]:v for k,v in pair.get('stage_counts',{}).items()} if terminal else {}
    survey=structural_survey_status(logs.get("trial.ngx-structural.log"))
    if survey["status"]!="unavailable":
        if survey["status"] not in ("accounted_snapshot","overflow"):
            status="incomplete_or_invalid"
        elif pair.get("present")!=survey["present"] or pair.get("total")!=survey["total"]:
            status="inconsistent_snapshots"
        elif survey["overflow"] and status=="accounted_snapshots":
            status="overflow"
    # One terminal row per captured draw is not proof of global coverage:
    # the owner gate, overflow, opaque counts and hard failures remain.
    return {"status":status,"logs":result,"terminal_dispositions":terminal,"dispositions":dispositions,
            "structural_survey":survey,"all_draws_evaluated":False,"activation_allowed":False}


def permissive_refusal_ranking(lines):
    """Retained refusal observations only, not coverage or frame impact."""
    summary=observer_aggregate_status(lines,512,raster=True)
    result={"status":summary["status"],"top3_selected_pairs":[],
            "ranking_complete":summary["status"]=="accounted_snapshot",
            "ranking_scope":"retained_selected_depth_snapshot",
            "retained_snapshot_complete":summary["status"]=="accounted_snapshot",
            "selected_pair_count":0,"selected_refusal_draws":0,
            "full_draw_admission_evaluated":False}
    if summary["status"] not in ("accounted_snapshot","overflow"):
        return result
    counts={}
    for line in lines[1:]:
        row=dict(part.split("=",1) for part in line.split())
        selected=row["state"].split(",")[0]
        if selected not in ("0","1"):
            return {**result,"status":"invalid_or_incomplete"}
        if selected=="1":
            key=(row["vs"],row["ps"],int(row["stage"]))
            counts[key]=counts.get(key,0)+int(row["count"])
    result.update(present=summary["present"],overflow=summary["overflow"],
        selected_pair_count=len(counts),selected_refusal_draws=sum(counts.values()),
        top3_selected_pairs=[{"vs":k[0],"ps":k[1],"stage":k[2],"refused_draws":n}
            for k,n in sorted(counts.items(),key=lambda item:(-item[1],item[0]))[:3]])
    return result


def permissive_publication_observation(record):
    """Correlate the private first-image witness; never qualify A61/A62/A63.

    Process-lifetime first-event markers are not per-frame GPU readbacks.
    A short run may have markers before the next bounded counter sample.
    Preserve negative evidence independently of an earlier joined image.
    """
    result={"status":"unavailable","game_verified":False,"deployable":False,
            "activation_allowed":False,"strict_qualification_allowed":False,
            "visual_quality_verified":False,"sampled_joined_images":None,
            "shifted_interval_aborted":None,"partial_raster_miss_observed":None,
            "history_discard_observed":None,"fault_evidence":False,
            "evaluation_failure_evidence":None,"output_handoff_failure_evidence":None}
    if not isinstance(record,dict):
        return {**result,"status":"invalid_evidence"}
    if record.get("mode")!="permissive_diagnostic":
        return result
    logs=record.get("logs")
    invalid=record.get("invalid_logs",[])
    if not isinstance(logs,dict) or not isinstance(invalid,list):
        return {**result,"status":"invalid_evidence"}
    marker_file="trial.ngx-permissive.log"
    required=(marker_file,"trial.ngx-host.log","trial.ngx-eval.log","trial.ngx-progress.log")
    crash=record.get("application_crash_check")
    crash_observed=isinstance(crash,dict) and crash.get("status")=="game_crash_event"
    result["application_crash_observed"]=crash_observed
    result["fault_evidence"]=crash_observed or "trial.ngx-fault.log" in logs or "trial.ngx-fault.log" in invalid
    if any(name in invalid for name in required):
        return {**result,"status":"invalid_evidence"}
    markers=logs.get(marker_file)
    if markers is None:
        return result
    if not qualification_marker_lines(markers):
        return {**result,"status":"invalid_evidence"}
    ordered=("diagnostic_permissive_mode","diagnostic_native_interval_ready","diagnostic_warmup_armed",
             "diagnostic_geometry_submitted","diagnostic_partial_raster_sealed",
             "diagnostic_compose_submitted","diagnostic_compose_present_join")
    negative=("diagnostic_shifted_interval_aborted","diagnostic_partial_raster_miss","diagnostic_history_discarded")
    identity=None;seen={};writer_states=set()
    for i,line in enumerate(markers):
        # Pass109 added bounded state witnesses to this same log. They
        # never establish a publication marker or replace SDK evidence.
        writer=re.fullmatch(r"diagnostic_scene_writer interval=([1-9]\d{0,19}) ordinal=([1-9]\d{0,19}) native_color=([01]) state=(none|binding|draw|depth|topology|viewport_count|viewport_extent_or_range|secondary_viewport|predication_or_stage|shader|stream_output|raster_or_scissor|sample_mask|blend_or_mask|logic_op) pid=(\d{1,10}) tid=(\d{1,10}) value=0x(00000000|00000001)",line)
        if writer:
            interval,ordinal,native_color,state,pid,tid,value=writer.groups()
            if (int(interval)>2**64-1 or int(ordinal)>2**64-1 or
                identity!=(pid,tid) or value in writer_states or
                (state=="none")!=(value=="00000000") or
                "diagnostic_geometry_submitted" not in seen):
                return {**result,"status":"invalid_evidence"}
            writer_states.add(value)
            continue
        m=re.fullmatch(r"([a-z_]+) pid=(\d{1,10}) tid=(\d{1,10}) value=0x([0-9a-f]{8})",line)
        if not m:return {**result,"status":"invalid_evidence"}
        name,pid,tid,value=m.groups()
        if (name not in ordered+negative or name in seen or
            value!=("00000001" if name in negative else "00000000") or
            (identity is not None and identity!=(pid,tid))):
            return {**result,"status":"invalid_evidence"}
        identity=(pid,tid);seen[name]=i
    result["shifted_interval_aborted"]="diagnostic_shifted_interval_aborted" in seen
    result["partial_raster_miss_observed"]="diagnostic_partial_raster_miss" in seen
    result["history_discard_observed"]="diagnostic_history_discarded" in seen
    eval_lines=logs.get("trial.ngx-eval.log")
    if qualification_marker_lines(eval_lines):
        result["evaluation_failure_evidence"]=any(x.startswith("ngx_evaluate_failed ") for x in eval_lines)
        result["output_handoff_failure_evidence"]=any(x.startswith("ngx_output_handoff_failed ") for x in eval_lines)
    present=[name for name in ordered if name in seen]
    if present!=list(ordered[:len(present)]) or not present or [seen[name] for name in present]!=sorted(seen[name] for name in present):
        return {**result,"status":"invalid_evidence"}
    result["last_observed_marker"]=present[-1]
    keys=("sample","present","jitter_ok","diagnostic_seal","diagnostic_compose","diagnostic_present",
          "seal_ok","compose_ok","present_join")
    rows=strict_progress_rows(logs.get("trial.ngx-progress.log"),keys)
    if rows is not None:
        if any(r["seal_ok"] or r["compose_ok"] or r["present_join"] or
               r["diagnostic_seal"]>r["present"] or
               r["diagnostic_present"]>min(r["present"],r["jitter_ok"],r["diagnostic_compose"],r["diagnostic_seal"]) or
               r["diagnostic_compose"]>min(r["present"],r["diagnostic_seal"],r["jitter_ok"]) for r in rows):
            return {**result,"status":"invalid_evidence"}
        if any(after[k]-before[k]>after["present"]-before["present"]
               for before,after in zip(rows,rows[1:]) for k in ("diagnostic_seal","diagnostic_compose","diagnostic_present")):
            return {**result,"status":"invalid_evidence"}
        result["sampled_joined_images"]=rows[-1]["diagnostic_present"]
        if result["sampled_joined_images"] and len(present)!=len(ordered):
            return {**result,"status":"invalid_evidence"}
    elif "trial.ngx-progress.log" in logs:
        return {**result,"status":"invalid_evidence"}
    if len(present)!=len(ordered):
        return {**result,"status":"route_incomplete"}
    # Same owner across separate files; their independent event order is
    # not a per-frame timestamp join. NGX success is the SDK's enum (1).
    pid,tid=identity
    def matched_sequence(filename,expected):
        lines=logs.get(filename)
        if not qualification_marker_lines(lines):
            return False
        found=[]
        for label,value in expected:
            hits=[i for i,line in enumerate(lines) if line.startswith(label+" ")]
            if len(hits)!=1 or lines[hits[0]]!=f"{label} pid={pid} tid={tid} value=0x{value}":
                return False
            found.append(hits[0])
        return found==sorted(found)
    if not matched_sequence("trial.ngx-host.log",(("host_ngx_start_return","00000000"),)) or not matched_sequence(
        "trial.ngx-eval.log",(("ngx_evaluate_enter","00000000"),("ngx_evaluate_succeeded","00000001"),
                              ("ngx_output_handoff_succeeded","00000000"))):
        return {**result,"status":"sdk_witness_missing_or_invalid"}
    result["process_id"]=int(pid);result["thread_id"]=int(tid)
    result["status"]=("publication_observed_with_crash" if crash_observed else "publication_observed") if result["sampled_joined_images"] else (
        "publication_markers_with_crash" if crash_observed else "publication_markers_only")
    return result


def ngx_parameter_observation(record):
    """Private request/container evidence, not actual model or publication proof."""
    result={"status":"unavailable","model_verified":False,"game_verified":False,
            "strict_qualification_allowed":False,"preset_readback":"unavailable"}
    name="trial.ngx-contract.log"
    if not isinstance(record,dict):
        return {**result,"status":"invalid_evidence"}
    logs=record.get("logs")
    invalid=record.get("invalid_logs",[])
    if not isinstance(logs,dict) or not isinstance(invalid,list) or name in invalid:
        return {**result,"status":"invalid_evidence"}
    if name not in logs:
        return result
    lines=logs[name]
    if not qualification_marker_lines(lines) or not 1<=len(lines)<=3:
        return {**result,"status":"invalid_evidence"}
    suffix=r" pid=(\d{1,10}) tid=(\d{1,10}) value=0x([0-9a-f]{8})"
    create=re.fullmatch(r"ngx_create_config mode=(dlaa|quality) preset=(\d{1,10}) rw=(\d{1,5}) rh=(\d{1,5}) ow=(\d{1,5}) oh=(\d{1,5}) flags=(\d{1,10})"+suffix,lines[0])
    if not create:
        return {**result,"status":"invalid_evidence"}
    mode,preset,rw,rh,ow,oh,flags,pid,tid,value=create.groups()
    preset,rw,rh,ow,oh,flags=map(int,(preset,rw,rh,ow,oh,flags))
    # Exact pinned NVIDIA defs: M=13, HDR=1, MVLowRes=2,
    # MVJittered=4, DepthInverted=8, AutoExposure=64.
    if (value!="00000000" or preset!=13 or not all(0<x<=16384 for x in (rw,rh,ow,oh)) or
        ow<64 or oh<36 or flags&~0x4f or flags&0x41!=0x41 or
        not (flags&0x8) or bool(flags&0x4) or
        (mode=="dlaa" and (rw,rh)!=(ow,oh)) or
        (mode=="quality" and (not flags&2 or rw>=ow or rh>=oh or abs(rw*oh-rh*ow)>rh*ow//100))):
        return {**result,"status":"invalid_evidence"}
    result.update(status="create_config_observed",mode=mode,preset_requested="M",
                  render_extent=[rw,rh],output_extent=[ow,oh],hdr=True,auto_exposure=True,
                  motion_low_resolution=bool(flags&2),mv_low_res_flag=bool(flags&2),
                  motion_vector_layout="undilated_render_resolution" if flags&2 else "dilated_full_size",
                  motion_jittered=bool(flags&4),depth_inverted=bool(flags&8))
    if len(lines)>=2:
        readback=re.fullmatch(r"ngx_preset_parameter_readback preset=(\d{1,10})"+suffix,lines[1])
        if not readback:
            return {**result,"status":"invalid_evidence"}
        observed,rpid,rtid,rc=readback.groups()
        observed=int(observed)
        if (rpid,rtid)!=(pid,tid) or observed>0xffffffff or (rc!="00000001" and observed!=0):
            return {**result,"status":"invalid_evidence"}
        result["preset_readback_result"]="0x"+rc
        result["preset_readback"]=("matches_request" if observed==preset else "differs_from_request") if rc=="00000001" else "unsupported_or_failed"
        if rc=="00000001":
            result["preset_parameter_value"]=observed
    if len(lines)==3:
        evaluation=re.fullmatch(r"ngx_eval_request rw=(\d{1,5}) rh=(\d{1,5}) exposure_texture=([01]) pre_exposure_unit=([01]) exposure_scale_unit=([01]) reset=([01])"+suffix,lines[2])
        if not evaluation:
            return {**result,"status":"invalid_evidence"}
        ew,eh,texture,pre,scale,reset,epid,etid,erc=evaluation.groups()
        if ((epid,etid)!=(pid,tid) or erc!="00000000" or (int(ew),int(eh))!=(rw,rh) or
            texture!="0" or scale!="1" or reset!="1"):
            return {**result,"status":"invalid_evidence"}
        result.update(status="first_evaluation_request_observed",exposure_texture=False,
                      pre_exposure_unit=pre=="1",exposure_scale_unit=True,first_reset=True)
    return result


def diagnostic_warmup_observation(record):
    """First-occurrence witnesses, not a frequency census or a safety gate."""
    result={"status":"unavailable","exact_native_present_observed":False,
            "max_observed_native_streak":0,"prototype_fast_arm_observed":False,"prototype_endpoint_arm":None,"sealed_present_refusals":[],
            "activation_allowed":False}
    name="trial.ngx-warmup.log"
    if record.get("mode")!="permissive_diagnostic":
        return result
    logs=record.get("logs",{})
    if name in record.get("invalid_logs",[]):
        return {**result,"status":"invalid_evidence"}
    if name not in logs:
        return result
    lines=logs[name]
    if not qualification_marker_lines(lines) or not 1<=len(lines)<=32:
        return {**result,"status":"invalid_evidence"}
    suffix=r" pid=(\d{1,10}) tid=(\d{1,10}) value=0x([0-9a-f]{8})"
    deferred_values={"wait":"00000000","rejected":"80004005","stable":"00000000",
                     "boundary":"00000001","witness_missing":"00000001","shader_burst":"00000001",
                     "shader_busy":"00000001","foreign":"00000001","sample":"00000000",
                     "recheck":"00000001","terminal":"80004005"}
    deferred=[]
    native=[]
    deferred_identity=None
    for line in lines:
        if not line.startswith("native_deferred_activation_"):
            native.append(line)
            continue
        m=re.fullmatch(r"native_deferred_activation_([a-z_]+)"+suffix,line)
        if not m:
            return {**result,"status":"invalid_evidence"}
        marker,pid,tid,value=m.groups()
        if (deferred_values.get(marker)!=value or marker in deferred or
            (deferred_identity is not None and deferred_identity!=(pid,tid)) or
            (not deferred and marker not in ("wait","rejected")) or
            (deferred and marker in ("wait","rejected")) or
            ("rejected" in deferred or "stable" in deferred or "terminal" in deferred)):
            return {**result,"status":"invalid_evidence"}
        deferred_identity=(pid,tid)
        deferred.append(marker)
    if deferred:
        result["deferred_activation"]={"status":"stable" if "stable" in deferred else
            "rejected" if "rejected" in deferred or "terminal" in deferred else "waiting",
            "markers":deferred}
    if not native:
        return {**result,"status":"observed"}
    if len(native)>21:
        return {**result,"status":"invalid_evidence"}
    lines=native
    names=("raster_not_ready","next_geometry_not_ready","publication_not_ready","next_depth_not_ready",
           "selected_depth_mismatch","query_not_clear","present_mutation_or_query_loss",
           "present_ineligible","present_failed","context_conflict","resize_suspended")
    identity=deferred_identity
    seen=set()
    for line in lines:
        m=re.fullmatch(r"(diagnostic_exact_native_present|diagnostic_prototype_fast_arm|diagnostic_prototype_endpoint_arm mask=\d{1,4} mutation=[01] query_epoch=[01]|diagnostic_native_streak count=\d{1,2}|diagnostic_sealed_present_refusal bit=\d{1,2} mask=\d{1,4} streak=\d{1,2})"+suffix,line)
        if not m:
            return {**result,"status":"invalid_evidence"}
        label,pid,tid,value=m.groups()
        if identity is not None and identity!=(pid,tid):
            return {**result,"status":"invalid_evidence"}
        identity=(pid,tid)
        if label=="diagnostic_exact_native_present":
            if value!="00000000" or result["exact_native_present_observed"]:
                return {**result,"status":"invalid_evidence"}
            result["exact_native_present_observed"]=True
        elif label=="diagnostic_prototype_fast_arm":
            if value!="00000000" or result["prototype_fast_arm_observed"] or result["max_observed_native_streak"]:
                return {**result,"status":"invalid_evidence"}
            result["prototype_fast_arm_observed"]=True
        elif label.startswith("diagnostic_prototype_endpoint_arm"):
            mask,mutation,epoch=(int(x.split("=")[1]) for x in label.split()[1:])
            if (value!="00000000" or not result["prototype_fast_arm_observed"] or
                result["prototype_endpoint_arm"] is not None or mask not in (64,65) or not (mutation or epoch)):
                return {**result,"status":"invalid_evidence"}
            result["prototype_endpoint_arm"]={"prior_mask":mask,"mutation_observed":bool(mutation),"query_epoch_changed":bool(epoch)}
        elif label.startswith("diagnostic_native_streak"):
            if result["prototype_fast_arm_observed"]:
                return {**result,"status":"invalid_evidence"}
            count=int(label.split("=")[1])
            if (value!="00000000" or not result["exact_native_present_observed"] or
                not 1<=count<=8 or count!=result["max_observed_native_streak"]+1):
                return {**result,"status":"invalid_evidence"}
            result["max_observed_native_streak"]=count
        else:
            bit,mask,streak=(int(x.split("=")[1]) for x in label.split()[1:])
            if value!="00000001" or not 0<=bit<11 or not 0<mask<2048 or not mask&(1<<bit) or bit in seen or not 0<=streak<=8:
                return {**result,"status":"invalid_evidence"}
            seen.add(bit)
            result["sealed_present_refusals"].append({"reason":names[bit],"mask":mask,"prior_streak":streak})
    result["status"]="observed"
    return result


def terminal_passthrough_observation(record):
    """One terminal marker, not a native stability or qualification proof."""
    name="trial.ngx-terminal.log"
    result={"status":"unavailable","activation_allowed":False}
    if record.get("mode")!="permissive_diagnostic":
        return result
    if name in record.get("invalid_logs",[]):
        return {**result,"status":"invalid_evidence"}
    logs=record.get("logs",{})
    if name not in logs:
        return result
    lines=logs[name]
    if not qualification_marker_lines(lines) or len(lines)!=1 or not re.fullmatch(
        r"diagnostic_terminal_native_passthrough pid=\d{1,10} tid=\d{1,10} value=0x00000000",lines[0]):
        return {**result,"status":"invalid_evidence"}
    return {**result,"status":"observed"}


def deferred_activation_census(record):
    """Bounded cumulative pre-attach evidence; never an activation gate."""
    name="trial.ngx-deferred-census.log"
    result={"status":"unavailable","snapshots":[],"activation_allowed":False}
    if record.get("mode")!="permissive_diagnostic":
        return result
    logs=record.get("logs",{})
    if name in record.get("invalid_logs",[]):
        return {**result,"status":"invalid_evidence"}
    if name not in logs:
        return result
    lines=logs[name]
    if not qualification_marker_lines(lines):
        return {**result,"status":"invalid_evidence"}
    keys=("seq","ms","n","ok","unsafe","miss","burst","busy","dup","max_create","best_ms","max_gap")
    pattern="deferred_census "+" ".join(key+r"=(\d{1,10})" for key in keys)+r" pid=(\d{1,10}) tid=(\d{1,10}) value=0x00000000"
    rows=[]
    identity=None
    previous={key:0 for key in keys}
    for line in lines:
        m=re.fullmatch(pattern,line)
        if not m:
            return {**result,"status":"invalid_evidence"}
        values=tuple(map(int,m.groups()))
        row=dict(zip(keys,values[:-2]))
        ident=values[-2:]
        if (any(v>0xffffffff for v in values) or (identity is not None and identity!=ident) or
            row["seq"]!=previous["seq"]+1 or row["ms"]-previous["ms"]<5000 or
            row["n"]<=previous["n"] or any(row[k]<previous[k] for k in keys) or
            row["ok"]+row["unsafe"]+row["miss"]>row["n"] or
            any(row[k]>row["n"] for k in ("burst","busy","dup")) or
            (row["burst"]>0)!=(row["max_create"]>8)):
            return {**result,"status":"invalid_evidence"}
        identity=ident
        rows.append(row)
        previous=row
    return {**result,"status":"observed","snapshots":rows}


def collect_trial_report(session, source_commit, cleanup, process_exit_code=None, mode='legacy_shader',
                         *, crash_check=None, build_identity=None, campaign=None):
    limits = {"trial.ngx-trial.log":8192, "trial.ngx-resize.log":8192, "trial.ngx-fault.log":8192, "trial.ngx-host.log":8192, "trial.ngx-jitter.log":8192, "trial.ngx-camera-pair.log":8192, "trial.ngx-patch-audit.log":8192, "trial.ngx-memory.log":8192, "trial.ngx-callback-time.log":8192, "trial.ngx-material.log":8192, "trial.ngx-eval.log":8192, "trial.ngx-compose.log":8192, "trial.ngx-contract.log":8192,
              "trial.ngx-progress.log":64*3072, "trial.ngx-refusals.log":513*384, "trial.ngx-stall.log":8192, "trial.ngx-raster.log":513*2048, "trial.ngx-pairs.log":513*2048, "trial.ngx-structural.log":513*2048, "trial.ngx-permissive.log":8192, "trial.ngx-warmup.log":8192, "trial.ngx-deferred-census.log":8192, "trial.ngx-terminal.log":8192, "trial.ngx-retry.log":8192, "trial.ngx-late-depth.log":8192, "trial.ngx-postcompose.log":8192, "trial.ngx-route.log":8192, "trial.ngx-camera-selection.log":8192, "trial.ngx-present-callers.log":8192,
              "trial.bridge.log":8192, "trial.hooks.log":8192}
    logs, unavailable, invalid_logs = {}, [], []
    for name, limit in limits.items():
        path = session/name
        try:
            if path.is_symlink() or regular(path).st_size > limit:
                raise ValueError("invalid log")
            with path.open('rb') as f:
                data = f.read(limit+1)
            if len(data) > limit:
                raise ValueError("oversize log")
            if name in ('trial.ngx-progress.log','trial.ngx-patch-audit.log','trial.ngx-camera-pair.log','trial.ngx-callback-time.log',
                        'trial.ngx-trial.log','trial.ngx-host.log','trial.ngx-resize.log','trial.ngx-fault.log','trial.ngx-contract.log',
                        'trial.ngx-refusals.log','trial.ngx-raster.log','trial.ngx-pairs.log','trial.ngx-structural.log','trial.ngx-permissive.log','trial.ngx-warmup.log','trial.ngx-deferred-census.log','trial.ngx-terminal.log','trial.ngx-retry.log','trial.ngx-late-depth.log','trial.ngx-postcompose.log','trial.ngx-route.log','trial.ngx-camera-selection.log') or (
                        mode=='permissive_diagnostic' and name=='trial.ngx-eval.log'):
                # Preserve blank lines and a torn final record for strict
                # evidence logs. A malformed existing file is not absence.
                # Keep physical ring order and every record, including
                # malformed/blank records. Qualification sorts only after
                # strict validation. Do not turn a torn final record into
                # a valid sample by stripping the missing terminator.
                raw = data.decode('ascii',errors='replace').split('\n')
                if data.endswith(b'\n'):
                    raw.pop()
                else:
                    raw.append('') # invalid framing, including empty file
                lines = [line.removesuffix('\r').rstrip(' ') for line in raw]
            else:
                lines = [line.rstrip() for line in data.decode('ascii',errors='replace').splitlines() if line.strip()]
            logs[name] = lines
        except (OSError,ValueError):
            unavailable.append(name)
            if path.exists() or path.is_symlink():
                invalid_logs.append(name)
    report = {"schema":1,"scope":"private functional trial status only","source_commit":source_commit,
              "cleanup":cleanup,"process_exit_code":process_exit_code,"mode":mode,"logs":logs,"unavailable":unavailable,"invalid_logs":invalid_logs,
              "application_crash_check":crash_check if crash_check is not None else
                  {"status":"unavailable","matching_events":None},
              "game_verified":False,"deployable":False,
              "progress_summary":summarize_trial_progress(logs.get("trial.ngx-progress.log"))}
    if build_identity is not None:
        report["build_identity"]=build_identity
    if campaign is not None:
        report["campaign_requested"]=campaign
        report["session_id"]=session.name
    report["camera_pair"]=parse_camera_pair(logs.get("trial.ngx-camera-pair.log"))
    report["camera_patch_audit"]=parse_patch_audit(logs.get("trial.ngx-patch-audit.log"))
    report["callback_timing"]=parse_callback_timing(logs.get("trial.ngx-callback-time.log"))
    report["resize_observation"]=resize_observation(report)
    report["ngx_parameter_observation"]=ngx_parameter_observation(report)
    if mode == 'permissive_diagnostic':
        report['observer_census'] = observer_census_status(logs)
        report['diagnostic_warmup']=diagnostic_warmup_observation(report)
        report['deferred_activation_census']=deferred_activation_census(report)
        report['terminal_passthrough']=terminal_passthrough_observation(report)
        report['diagnostic_only']=True
        report['strict_qualification_allowed']=False
        report['permissive_publication']=permissive_publication_observation(report)
        report['permissive_refusal_ranking']=permissive_refusal_ranking(logs.get('trial.ngx-raster.log'))
    if mode == 'coverage_only':
        report['observer_census'] = observer_census_status(logs)
        report['coverage_stage_a_numeric_pass'] = sustained_coverage_preflight(report)
    if mode == 'jitter_only':
        report['jitter_stage_b_numeric_pass'] = sustained_jitter_only(report)
    output = session/'trial-report.json'
    exclusive_write(output,(json.dumps(report,indent=2)+'\n').encode('utf-8'))
    return output

def trial_build_identity(build,source,*,permissive_diagnostic=False):
    payload=directory(build/"proxy/Release")
    hashes=load_build_receipt(build,payload,source,permissive_diagnostic=permissive_diagnostic)
    runtime=sdk_runtime(build)
    return payload,runtime,{"source_commit":source,"proxy_sha256":hashes,
                            "ngx_runtime_sha256":digest(runtime/"nvngx_dlss.dll")}


def run(folder, build, project, evaluation_only=False, viewport_trial=False, *, campaign=None, projection_trial=False, coverage_only=False, jitter_only=False, expected_identity=None, resize_trial=False, permissive_diagnostic=False):
    if permissive_diagnostic and (expected_identity is not None or resize_trial or campaign not in (None,'main_campaign')):
        raise ValueError('permissive diagnostic is an independent base-only trial')
    if resize_trial and (not projection_trial or campaign!="main_campaign" or expected_identity is None):
        raise ValueError("resize trial requires same-build base projection route")
    if sum(map(bool, (evaluation_only, viewport_trial, projection_trial, coverage_only,jitter_only,permissive_diagnostic))) > 1:
        raise ValueError('experimental modes are mutually exclusive')
    require_closed()
    source_commit = current_source_commit()
    payload,runtime,build_identity=trial_build_identity(build,source_commit,permissive_diagnostic=permissive_diagnostic)
    if expected_identity is not None and build_identity!=expected_identity:
        raise ValueError("private qualification build identity changed")
    hashes=build_identity["proxy_sha256"]
    if folder == build or folder in build.parents or build in folder.parents:
        raise ValueError("private build must be outside game folder")
    guid = uuid.UUID(project)
    if not guid.int:
        raise ValueError("use your own valid authorized project GUID")
    session = build/("trial-"+uuid.uuid4().hex)
    session.mkdir()
    data = session/"ngx-data"
    data.mkdir()
    trace = session/"trial"
    if any(len(str(p)) >= 980 for p in (runtime,data,trace)):
        raise ValueError("trial path too long")
    print("Private trial only; AA Off, offline solo.")
    if permissive_diagnostic:
        print('PRIVATE PERMISSIVE DIAGNOSTIC: main campaign only, mixed jitter and camera-only motion. Not visual quality, coverage or release evidence. Close immediately on anomalies.')
    elif evaluation_only:
        print("Isolated unjittered NGX evaluation only; original image and geometry retained. Not DLAA quality validation.")
    elif viewport_trial:
        print("Experimental shared viewport DLAA; native isolated evaluation must succeed before jitter. Pass and motion conventions remain hypotheses.")
    elif jitter_only:
        print("Stage B: 600 clean native preflight frames before up to 600 shifted frames; no NGX evaluation. A late rejection cannot undo earlier draws in that frame.")
    elif coverage_only:
        print("Stage A: projection preflight and seal only; native geometry/image, no jitter submission or NGX evaluation.")
    elif projection_trial:
        print("Experimental native projection DLAA; exact main-depth and motion joins, coverage-only preflight, native fallback.")
    else:
        print("Experimental legacy shader-based native-resolution DLAA.")
    print("Unverified geometry/color/owner assumptions; resize disables DLAA. Close game on anomalies.")
    if input("Game and launcher closed, AA Off already set, authorized SDK use, proceed? [y/N] ").strip().lower() != "y":
        return
    require_closed()
    # Revalidate both the current source and the exact private build receipt
    # after user confirmation, including the diagnostic build-mode bit.
    _,_,confirmed=trial_build_identity(build,current_source_commit(),permissive_diagnostic=permissive_diagnostic)
    if confirmed!=build_identity or (expected_identity is not None and confirmed!=expected_identity):
        raise ValueError("private build/source identity changed before installation")
    hashes = install(folder,payload,expected_hashes=hashes)
    print("Private trial installed. Recovery: rerun with uninstall and the same game folder.",flush=True)
    process_exit_code = None
    launch_start = None
    try:
        for name, expected in REQUIRED.items():
            if digest(folder/name) != expected:
                raise ValueError("original game binary changed")
        for name, expected in hashes.items():
            if digest(folder/name) != expected:
                raise ValueError("installed proxy changed")
        launch_start = datetime.now(timezone.utc)
        process = subprocess.Popen([str(folder/"FarCry4.exe")],cwd=folder,
                                   env=trial_env(runtime,data,guid,trace,evaluation_only,viewport_trial,coverage_only,jitter_only,permissive_diagnostic))
        if resize_trial:
            print("Load the same base offline save; play normally until DLAA has published. Inspect image stability before resize.")
            print("Only then change the display resolution once using the game menu. Return to active gameplay for at least 60 Presents; do not change AA. Close on any anomaly.")
        elif campaign:
            print("Load the offline save for:", campaign)
            print("Inspect movement, foliage, HUD/menu, bands and display mode. Do not resize or change AA.")
        else:
            print("Load the same offline save; inspect movement, image stability, bands and HUD. Do not resize or change AA.")
        process_exit_code = process.wait()
    finally:
        # The launcher may outlive the initial process. Never infer closure.
        print("Close ALL Far Cry 4 and launcher processes.")
        cleanup = None
        if input("Remove the three trial DLLs now? [y/N] ").strip().lower() == "y":
            require_closed()
            cleanup = uninstall(folder)
            print(json.dumps(cleanup,indent=2))
        else:
            print("Files may remain; use uninstall after closing the game.")
        print("Local trial logs:",session)
        mode = 'permissive_diagnostic' if permissive_diagnostic else 'jitter_only' if jitter_only else 'coverage_only' if coverage_only else 'evaluation_only' if evaluation_only else 'viewport' if viewport_trial else 'projection' if projection_trial else 'legacy_shader'
        crash_check = application_crash_check(launch_start, datetime.now(timezone.utc))
        print("Windows application crash check:", crash_check["status"])
        report = collect_trial_report(session,source_commit,cleanup,process_exit_code,mode,crash_check=crash_check,build_identity=build_identity,campaign=campaign)
        if not campaign or permissive_diagnostic:
            print("Return only this diagnostic report:",report)
        log = trace.with_name(trace.name+".ngx-trial.log")
        if log.is_file() and not log.is_symlink() and log.stat().st_size <= 8192:
            print(log.read_text(encoding="ascii",errors="replace"))
        else:
            print("No private trial status log: activation/publication not established.")
    return report

CAMPAIGNS = ("main_campaign", "valley_of_the_yetis")

def strict_progress_rows(lines, keys, *, resettable=()):
    """Qualification-only parser of a bounded cumulative progress ring.
    Physical slot order is irrelevant; missing windows never bridge.
    Unlike the diagnostic summary, malformed/duplicate/reset records
    invalidate qualification rather than being silently skipped.
    """
    if not isinstance(lines,list) or not 1<=len(lines)<=64:
        return None
    rows={}
    for line in lines:
        if not isinstance(line,str) or len(line)>3072 or not re.fullmatch(r"sample=\d+(?: [a-z_]+=\d+)+",line):
            return None
        pairs=[x.split("=",1) for x in line.split()]
        if any(len(v)>20 for _,v in pairs):
            return None
        row={k:int(v) for k,v in pairs}
        if len(row)!=len(pairs) or any(v>2**64-1 for v in row.values()) or any(k not in row for k in keys):
            return None
        if row["sample"] in rows:
            return None
        rows[row["sample"]]=row
    ordered=[rows[k] for k in sorted(rows)]
    for previous,current in zip(ordered,ordered[1:]):
        if current["present"]<=previous["present"] or any(current[k]<previous[k] for k in keys if k not in resettable):
            return None
    return ordered


def sustained_viewport_publication(record, required_windows=1):
    """Require the latest contiguous complete sampled 60-Present windows.
    This is a conservative launch gate, not visual/model/release attestation.
    """
    logs=record.get("logs")
    if not isinstance(logs,dict) or type(required_windows) is not int or not 1<=required_windows<=55:
        return False
    keys=("sample","present","present_join","compose_ok","jitter_ok",
          "geometry_rejected","history_discard")
    rows=strict_progress_rows(logs.get("trial.ngx-progress.log"),keys)
    if rows is None:
        return False
    streak=0
    for previous,values in zip(rows,rows[1:]):
        delta={key:values[key]-previous[key] for key in keys}
        if (delta["sample"]==1 and delta["present"]==60 and
            delta["present_join"]==60 and delta["compose_ok"]==60 and
            delta["jitter_ok"]>=60 and delta["geometry_rejected"]==0 and
            delta["history_discard"]==0):
            streak+=1
        else:
            streak=0
    return streak>=required_windows


def sustained_jitter_only(record):
    # Completion marker is emitted only by the 600+600 runtime gate.
    # Require sampled counters too; a run exited before the next snapshot
    # is deliberately not accepted.
    logs=record.get("logs")
    if record.get("mode")!="jitter_only" or not isinstance(logs,dict):
        return False
    markers=logs.get("trial.ngx-trial.log",[])
    if not isinstance(markers,list) or not any(isinstance(x,str) and re.fullmatch(
            r"native_jitter_only_completed pid=\d+ tid=\d+ value=0x00000000",x) for x in markers):
        return False
    if any(isinstance(x,str) and x.startswith("native_jitter_only_aborted ") for x in markers):
        return False
    zero=("jitter_only_failed","jitter_rejected","depth_route","motion_captured","copy_joined","compose_attempt","compose_ok","present_join")
    keys=("sample","present","jitter_only_native_frames","jitter_only_shifted_frames","jitter_ok")+zero
    native="jitter_only_native_frames";shifted="jitter_only_shifted_frames"
    # The native counter is a consecutive streak, not a cumulative
    # counter. It can reset before arming but never after reaching 600.
    rows=strict_progress_rows(logs.get("trial.ngx-progress.log"),keys,resettable=(native,))
    if rows is None or any(any(row[k] for k in zero) or
        row[native]>600 or row[shifted]>600 or row[native]+row[shifted]>row["present"] or
        (row[shifted] and row[native]!=600) or row[shifted]>row["jitter_ok"] or
        (row[native]<600 and row["jitter_ok"]) for row in rows):
        return False
    for before,after in zip(rows,rows[1:]):
        elapsed=after["present"]-before["present"]
        if (before[native]==600 and after[native]!=600) or (
            max(0,after[native]-before[native])+after[shifted]-before[shifted]>elapsed):
            return False
        if after[native]<before[native] and after[native]>=elapsed:
            # A genuine reset consumes at least one Present; the new
            # streak must fit in the remaining interval.
            return False
    t=rows[-1]
    return t[native]==600 and t[shifted]==600 and t["jitter_ok"]>=600

def sustained_coverage_preflight(record, required_seals=570):
    """600 contiguous selected ordinary Presents with observed scene activity.
    Numeric evidence only, not visual proof.
    """
    if type(required_seals) is not int or not 570<=required_seals<=600:
        return False
    logs=record.get("logs")
    if record.get("mode")!="coverage_only" or not isinstance(logs,dict):
        return False
    markers=logs.get("trial.ngx-trial.log",[])
    if not isinstance(markers,list) or not any(isinstance(x,str) and re.fullmatch(
            r"native_projection_coverage_only pid=\d+ tid=\d+ value=0x00000000",x) for x in markers):
        return False
    lines=logs.get("trial.ngx-progress.log")
    if not isinstance(lines,list) or len(lines)>64:
        return False
    keys=("sample","present","coverage_scene_present","coverage_sealed_present","jitter_ok",
          "jitter_rejected","depth_route","motion_captured","compose_attempt","compose_ok","present_join")
    rows=strict_progress_rows(lines,keys)
    if rows is None or any(any(v[k] for k in keys[4:]) or
        v["coverage_sealed_present"]>v["coverage_scene_present"] or
        v["coverage_scene_present"]>v["present"] for v in rows):
        return False
    window=[]
    prev=None
    passed=False
    for v in rows:
        if prev is not None:
            d={k:v[k]-prev[k] for k in keys}
            if not 0<=d["coverage_sealed_present"]<=d["coverage_scene_present"]<=d["present"]:
                return False
            if d["sample"]==1 and d["present"]==60 and d["coverage_scene_present"]==60:
                window.append(d["coverage_sealed_present"])
                window=window[-10:]
                if len(window)==10 and sum(window)>=required_seals:
                    passed=True
            else:
                window=[]
        prev=v
    return passed

def sustained_projection_publication(record):
    """A projection-specific actual submission witness plus sustained joins.
    The requested mode alone is not proof that a projection draw executed.
    """
    logs = record.get("logs")
    if record.get("mode") != "projection" or not isinstance(logs, dict):
        return False
    lines = logs.get("trial.ngx-trial.log")
    if not isinstance(lines, list):
        return False
    actual = any(isinstance(line,str) and re.fullmatch(
        r"native_geometry_submitted pid=\d+ tid=\d+ value=0x00000000",line) for line in lines)
    wrong = any(isinstance(line,str) and line.startswith("native_viewport_geometry_submitted ") for line in lines)
    return actual and not wrong and sustained_viewport_publication(record, required_windows=10)

def run_group(folder, build, project, *, projection_trial=False):
    """Two independent trials in the same explicitly selected mode, one build and one bounded report.
    A human report of no anomaly is not evidence of actual DLAA activation.
    Never launch the DLC after abnormal exit, incomplete rollback,
    refusal or missing sustained DLAA publication in the main campaign.
    """
    source = current_source_commit()
    output = build/("group-"+uuid.uuid4().hex+".json")
    mode = "projection" if projection_trial else "viewport"
    publication_key = "sustained_projection_publication" if projection_trial else "sustained_viewport_publication"
    publication_check = sustained_projection_publication if projection_trial else sustained_viewport_publication
    summary = {"schema":1, "scope":"private grouped functional trial",
               "source_commit":source, "mode":mode, "sessions":[],
               "completed":False, "game_verified":False, "deployable":False}
    try:
        for campaign in CAMPAIGNS:
            print("Functional session:", campaign, flush=True)
            report = run(folder,build,project,viewport_trial=not projection_trial,
                         projection_trial=projection_trial,campaign=campaign)
            if report is None:
                break
            if regular(report).st_size > 2*1024*1024:
                raise ValueError("oversize grouped session report")
            record = json.loads(report.read_text(encoding="utf-8"))
            if (record.get("source_commit") != source or record.get("mode") != mode or
                record.get("game_verified") is not False or record.get("deployable") is not False):
                raise ValueError("grouped session report mismatch")
            row = {"campaign_requested":campaign, "report":record,
                   "owner_visual_observation":"not_confirmed"}
            summary["sessions"].append(row)
            cleanup = record.get("cleanup")
            if (record.get("process_exit_code") != 0 or not isinstance(cleanup,dict) or
                cleanup.get("retained") != [] or set(cleanup.get("removed",[])) != set(NAMES)):
                break
            crash_check = record.get("application_crash_check")
            if (not isinstance(crash_check,dict) or crash_check.get("status") != "no_matching_event" or
                type(crash_check.get("matching_events")) is not int or crash_check["matching_events"] != 0):
                print("Crash event present or Windows event check unavailable; stop this grouped trial.")
                break
            require_closed()
            if matching_names(folder) & CONFLICTS:
                break
            # Explicit human observation, not inferred from successful exit.
            answer = input("Did you play the requested campaign without a new visible anomaly (including window mode, HUD and bands)? [y/N] ").strip().lower()
            row["owner_visual_observation"] = "no_anomaly_reported" if answer == "y" else "not_confirmed"
            row[publication_key] = publication_check(record)
            if answer != "y" or not row[publication_key]:
                if not row[publication_key]:
                    print("Sustained DLAA publication not established; stop this grouped trial.")
                break
        summary["completed"] = (len(summary["sessions"]) == len(CAMPAIGNS) and
            all(row["owner_visual_observation"] == "no_anomaly_reported" and
                row.get(publication_key) is True for row in summary["sessions"]))
        return summary["completed"]
    finally:
        exclusive_write(output,(json.dumps(summary,indent=2)+'\n').encode('utf-8'))
        print("Return only this grouped functional report:",output)

# Sticky bits are evidence loss, not a statement that a GPU query
# actually remained active. Blocked samples are sampled observations.
_QUERY_LOSS_BITS=((1,"invalid_begin"),(2,"duplicate_begin"),(4,"capacity_exceeded"),
                  (8,"unknown_end"),(16,"opaque_command_list"))


def qualification_blockers(record):
    logs=record.get("logs")
    # A process-lifetime fault record is negative evidence even if torn,
    # empty or unreadable. Never let a previous green sample override it.
    invalid=record.get("invalid_logs",[])
    if (not isinstance(invalid,list) or "trial.ngx-fault.log" in invalid or
        isinstance(logs,dict) and "trial.ngx-fault.log" in logs):
        return {"status":"fault_witness_or_invalid"}
    keys=("sample","present","query_loss","query_blocked_samples","raster_abort")
    rows=strict_progress_rows(logs.get("trial.ngx-progress.log"),keys) if isinstance(logs,dict) else None
    if rows is None or any(r["query_loss"]>31 or r["raster_abort"]>1 for r in rows):
        return {"status":"unavailable_or_invalid"}
    for before,after in zip(rows,rows[1:]):
        if before["query_loss"] & ~after["query_loss"]:
            return {"status":"unavailable_or_invalid"}
    latest=rows[-1]
    return {"status":"sampled","query_loss_mask":latest["query_loss"],
            "query_loss_reasons":[name for bit,name in _QUERY_LOSS_BITS if latest["query_loss"]&bit],
            "query_blocked_samples":latest["query_blocked_samples"],
            "raster_abort":bool(latest["raster_abort"])}


BASE_QUALIFICATION_STAGES=("coverage_only","jitter_only","projection")


def run_base_qualification(folder,build,project):
    """Explicit experimental base-game sequence, never a release gate.
    No DLC, no automatic shader admission, no skipping failed stages.
    Each launch retains the ordinary private-trial confirmation/rollback.
    """
    from camera_pair_audit import analyze
    source=current_source_commit()
    output=build/("base-qualification-"+uuid.uuid4().hex+".json")
    summary={"schema":1,"scope":"private base campaign staged qualification",
             "source_commit":source,"sessions":[],"completed":False,
             "stop_reason":"preflight_failed","game_verified":False,
             "deployable":False,"activation_allowed":False}
    try:
        _,_,identity=trial_build_identity(build,source)
        summary["build_identity"]=identity
        for stage,check in zip(BASE_QUALIFICATION_STAGES,
                               (sustained_coverage_preflight,sustained_jitter_only,sustained_projection_publication)):
            summary["stop_reason"]="build_identity_changed"
            _,_,current=trial_build_identity(build,current_source_commit())
            if current!=identity:
                break
            summary["stop_reason"]="stage_interrupted"
            print("Base campaign qualification stage:",stage,flush=True)
            report=run(folder,build,project,campaign="main_campaign",
                       coverage_only=stage=="coverage_only",jitter_only=stage=="jitter_only",
                       projection_trial=stage=="projection",expected_identity=identity)
            if report is None:
                summary["stop_reason"]="owner_cancelled"
                break
            if not 0<regular(report).st_size<=8*1024*1024:
                raise ValueError("invalid qualification session report size")
            record=json.loads(report.read_text(encoding="utf-8"))
            if (not isinstance(record,dict) or record.get("schema")!=1 or
                record.get("source_commit")!=source or record.get("mode")!=stage or
                record.get("build_identity")!=identity or record.get("game_verified") is not False or
                record.get("deployable") is not False):
                raise ValueError("qualification session report identity mismatch")
            row={"stage":stage,"report":record,"numeric_pass":check(record),
                 "blockers":qualification_blockers(record),
                 "owner_visual_observation":"not_confirmed"}
            summary["sessions"].append(row)
            cleanup=record.get("cleanup")
            crash=record.get("application_crash_check")
            if (type(record.get("process_exit_code")) is not int or record["process_exit_code"]!=0 or
                not isinstance(cleanup,dict) or cleanup.get("retained")!=[] or
                not isinstance(cleanup.get("removed"),list) or sorted(cleanup["removed"])!=sorted(NAMES)):
                summary["stop_reason"]="exit_or_rollback_failed";break
            if (not isinstance(crash,dict) or crash.get("status")!="no_matching_event" or
                type(crash.get("matching_events")) is not int or crash["matching_events"]!=0):
                summary["stop_reason"]="crash_check_failed";break
            require_closed()
            if matching_names(folder)&CONFLICTS:
                summary["stop_reason"]="remaining_conflict";break
            _,_,current=trial_build_identity(build,current_source_commit())
            if current!=identity:
                summary["stop_reason"]="build_identity_changed";break
            # Derive from raw logs, never from a caller's asserted pair status.
            # A captured pair is a real preflight refusal, not permission to
            # experiment with that water draw. Missing evidence is not proof.
            camera=analyze(record)
            row["camera_pair_analysis"]=camera
            if camera["status"]!="unavailable":
                summary["stop_reason"]="camera_pair_requires_offline_review";break
            blockers=row["blockers"]
            if blockers.get("query_loss_mask",0):
                summary["stop_reason"]="query_proof_lost";break
            if blockers.get("raster_abort"):
                summary["stop_reason"]="shifted_raster_aborted";break
            if not row["numeric_pass"]:
                summary["stop_reason"]="numeric_gate_failed";break
            if blockers["status"]!="sampled":
                summary["stop_reason"]="blocker_evidence_unavailable";break
            answer=input("Requested base-game scene tested without new visible anomaly? [y/N] ").strip().lower()
            if answer!="y":
                summary["stop_reason"]="owner_visual_not_confirmed";break
            row["owner_visual_observation"]="no_anomaly_reported"
        else:
            summary["completed"]=True
            summary["stop_reason"]="all_experimental_stages_passed"
        return summary["completed"]
    finally:
        exclusive_write(output,(json.dumps(summary,indent=2,allow_nan=False)+'\n').encode("utf-8"))
        print("Return only this base qualification report:",output)


def qualification_marker_lines(lines):
    # StartupTrace emits one complete ASCII line per event.
    if not isinstance(lines,list) or not 1<=len(lines)<=32:
        return False
    for line in lines:
        match=re.fullmatch(r"[ -~]+ pid=(\d{1,10}) tid=(\d{1,10}) value=0x[0-9a-f]{8}",line) if isinstance(line,str) and len(line)<256 else None
        if not match or any(not 0<int(v)<=0xffffffff for v in match.groups()):
            return False
    return True


def resize_observation(record):
    """Separate resize diagnostic; never establishes functional acceptance."""
    logs=record.get("logs")
    invalid=record.get("invalid_logs",[])
    if not isinstance(logs,dict) or not isinstance(invalid,list):
        return {"status":"invalid"}
    name="trial.ngx-resize.log"
    if name in invalid:
        return {"status":"invalid"}
    lines=logs.get(name)
    if name not in logs:
        return {"status":"unavailable"}
    if isinstance(lines,list) and any(isinstance(x,str) and x.startswith("native_resize_temporal_attempt_after_suspend ") for x in lines):
        return {"status":"invalid"}
    markers=logs.get("trial.ngx-trial.log")
    if ("trial.ngx-trial.log" in invalid or not qualification_marker_lines(lines) or
        not qualification_marker_lines(markers) or len(lines) not in (1,2)):
        return {"status":"invalid"}
    first=re.fullmatch(r"native_resize_return pid=(\d{1,10}) tid=(\d{1,10}) value=0x([0-9a-f]{8})",lines[0])
    if not first:
        return {"status":"invalid"}
    pid,tid,hr=first.groups()
    expected=f"fc4_ngx_trial_suspended_resize pid={pid} tid={tid} value=0x00000001"
    if [x for x in markers if x.startswith("fc4_ngx_trial_suspended_resize ")]!=[expected]:
        return {"status":"invalid"}
    result={"status":"resize_return_observed","hresult":"0x"+hr,"selected_present_witness":False}
    if len(lines)==2:
        if hr!="00000000" or lines[1]!=f"native_resize_60_selected_presents pid={pid} tid={tid} value=0x00000000":
            return {"status":"invalid"}
        result["status"]="resize_return_and_selected_presents_observed"
        result["selected_present_witness"]=True
    return result


def pre_dlaa_scene_gate(record,stage):
    """A61/A62 evidence gate; intentionally not DLAA publication permission."""
    if stage not in ("coverage_only","jitter_only") or not isinstance(record,dict) or record.get("mode")!=stage:
        return "stage_mismatch"
    cleanup=record.get("cleanup")
    crash=record.get("application_crash_check")
    if (type(record.get("process_exit_code")) is not int or record["process_exit_code"]!=0 or
        not isinstance(cleanup,dict) or cleanup.get("retained")!=[] or
        not isinstance(cleanup.get("removed"),list) or any(not isinstance(n,str) for n in cleanup["removed"]) or
        sorted(cleanup["removed"])!=sorted(NAMES)):
        return "exit_or_rollback_failed"
    if (not isinstance(crash,dict) or crash.get("status")!="no_matching_event" or
        type(crash.get("matching_events")) is not int or crash["matching_events"]!=0):
        return "crash_check_failed"
    blockers=qualification_blockers(record)
    if blockers.get("status")!="sampled" or blockers.get("query_loss_mask") or blockers.get("raster_abort"):
        return "query_or_raster_evidence_failed"
    logs=record["logs"]
    evidence_names={"trial.ngx-progress.log","trial.ngx-trial.log","trial.ngx-camera-pair.log","trial.ngx-patch-audit.log","trial.ngx-host.log"}
    invalid=record.get("invalid_logs",[])
    if not isinstance(invalid,list) or any(not isinstance(x,str) or x in evidence_names for x in invalid):
        return "invalid_evidence_log"
    # No-SDK qualification cannot produce either temporal execution log.
    if any(name in logs or name in invalid for name in ("trial.ngx-eval.log","trial.ngx-compose.log")):
        return "unexpected_temporal_log"
    if parse_camera_pair(logs.get("trial.ngx-camera-pair.log"))["status"]!="unavailable":
        return "camera_pair_requires_review"
    patch=parse_patch_audit(logs.get("trial.ngx-patch-audit.log"))
    if patch["status"]!="cpu_upload_invariance_observed":
        return "camera_patch_evidence_missing_or_invalid"
    marker="native_projection_coverage_only" if stage=="coverage_only" else "native_jitter_only_completed"
    markers=logs.get("trial.ngx-trial.log")
    if not qualification_marker_lines(markers):
        return "runtime_marker_identity_mismatch"
    if ("trial.ngx-resize.log" in logs or "trial.ngx-resize.log" in invalid or
        any(isinstance(line,str) and line.startswith("fc4_ngx_trial_suspended_") for line in markers)):
        return "runtime_suspended"
    identities=[]
    for line in markers:
        if isinstance(line,str) and line.startswith(marker+" "):
            m=re.fullmatch(re.escape(marker)+r" pid=(\d{1,10}) tid=(\d{1,10}) value=0x00000000",line)
            if not m:
                return "runtime_marker_identity_mismatch"
            identities.append(tuple(map(int,m.groups())))
    if identities!=[(patch["process_id"],patch["thread_id"])]:
        return "runtime_marker_identity_mismatch"
    host_lines=logs.get("trial.ngx-host.log")
    if not qualification_marker_lines(host_lines):
        return "qualification_no_sdk_evidence_missing"
    expected=f'host_qualification_no_sdk pid={patch["process_id"]} tid={patch["thread_id"]} value=0x00000000'
    if [x for x in host_lines if x.startswith("host_qualification_no_sdk ")]!=[expected]:
        return "qualification_no_sdk_evidence_missing"
    if any(x.startswith(("qualification_unexpected_","host_ngx_start_")) for x in host_lines):
        return "qualification_unexpected_sdk_path"
    samples={row["mode"]:row for row in patch["samples"]}
    if "preflight" not in samples or not samples["preflight"]["nonzero_patch"]:
        return "nonzero_preflight_patch_missing"
    if stage=="coverage_only":
        if any(line.startswith(("native_geometry_submitted ","native_jitter_only_completed ","native_jitter_only_aborted ")) for line in markers):
            return "unexpected_modified_submission"
        if "submitted" in samples:
            return "unexpected_modified_submission"
        if not sustained_coverage_preflight(record,594):
            return "coverage_99_pct_window_missing"
        # Also require >=99% cumulatively on sampled selected Presents.
        keys=("sample","present","coverage_scene_present","coverage_sealed_present","copy_joined")
        rows=strict_progress_rows(logs.get("trial.ngx-progress.log"),keys)
        if rows is None or any(row["copy_joined"] for row in rows):
            return "unexpected_or_unobserved_copy_join"
        end=rows[-1]
        if end["coverage_scene_present"]<600 or 100*end["coverage_sealed_present"]<99*end["coverage_scene_present"]:
            return "coverage_99_pct_cumulative_missing"
    else:
        if not sustained_jitter_only(record):
            return "jitter_600_plus_600_missing"
        sub=samples.get("submitted")
        pre=samples["preflight"]
        if not sub or not sub["nonzero_patch"] or sub["ordinal"]<=pre["ordinal"] or sub["interval"]<=pre["interval"]:
            return "nonzero_submission_patch_missing_or_unordered"
    return None


# The historical census still recognizes all twelve scene labels.
# The owner requires base DLAA before DLC, and UI-only Presents are not
# selected main-depth scene coverage. Do not equate a visual check to a pass.
BASE_NUMERIC_SCENES=("base_day","base_night_weather","base_interiors",
                     "base_vehicles","base_water","base_combat","base_minigames")
BASE_DEFERRED_VISUAL_SCENES=("base_cinematics","base_menus_map")
PRE_DLAA_SCOPE="private base-only A61/A62 scene qualification"


def qualification_plan():
    return [(stage,scene) for stage in ("coverage_only","jitter_only") for scene in BASE_NUMERIC_SCENES]


def qualification_scope_fields():
    return {"schema":3,"scope":PRE_DLAA_SCOPE,
            "numeric_scenes":list(BASE_NUMERIC_SCENES),
            "deferred_visual_scenes":list(BASE_DEFERRED_VISUAL_SCENES),
            "deferred_visual_verified":False,"dlc_verified":False}


def read_local_qualification_json(path,limit):
    if not 0<regular(path).st_size<=limit:
        raise ValueError("invalid qualification report size")
    with path.open("rb") as stream:
        data=stream.read(limit+1)
    if len(data)>limit:
        raise ValueError("invalid qualification report size")
    result=json.loads(data)
    if not isinstance(result,dict):
        raise ValueError("invalid qualification report")
    return result


def qualification_session_record(build,session_id,source,identity,stage,scene):
    if not isinstance(session_id,str) or not re.fullmatch(r"trial-[0-9a-f]{32}",session_id):
        raise ValueError("invalid qualification session identity")
    local=directory(build/session_id)
    if local.parent!=build or local.name!=session_id:
        raise ValueError("qualification session outside build")
    record=read_local_qualification_json(local/"trial-report.json",8*1024*1024)
    if (type(record.get("schema")) is not int or record["schema"]!=1 or
        record.get("scope")!="private functional trial status only" or
        record.get("source_commit")!=source or record.get("mode")!=stage or
        record.get("campaign_requested")!=scene or record.get("session_id")!=session_id or
        record.get("build_identity")!=identity or record.get("game_verified") is not False or
        record.get("deployable") is not False):
        raise ValueError("qualification report identity mismatch")
    return record


def qualification_installation_binding(folder):
    # Local path binding, not a fingerprint of the game data/settings.
    return hashlib.sha256(os.path.normcase(str(folder)).encode("utf-8")).hexdigest()


def load_pre_dlaa_evidence(path,build,source,identity,installation,*,completed):
    # Both resume and functional handoff re-read original local reports.
    # Completion requires the entire exact ordered plan, not a prefix.
    if type(completed) is not bool:
        raise ValueError("invalid qualification evidence purpose")
    expected_reason=("base_A61_A62_numeric_and_owner_observation_complete" if completed
                     else "owner_paused_after_validated_scene")
    if path.parent.resolve()!=build or not re.fullmatch(r"pre-dlaa-qualification-[0-9a-f]{32}\.json",path.name):
        raise ValueError("resume report must belong to this private build")
    saved=read_local_qualification_json(path,128*1024*1024)
    if (type(saved.get("schema")) is not int or
        any(saved.get(k)!=v for k,v in qualification_scope_fields().items()) or
        saved.get("deferred_visual_verified") is not False or saved.get("dlc_verified") is not False or
        saved.get("source_commit")!=source or saved.get("build_identity")!=identity or
        saved.get("installation_binding")!=installation or saved.get("completed") is not completed or
        saved.get("stop_reason")!=expected_reason or
        any(saved.get(k) is not False for k in ("game_verified","deployable","activation_allowed","gpu_jitter_verified"))):
        raise ValueError("qualification evidence does not match purpose or build")
    plan=qualification_plan()
    rows=saved.get("sessions")
    if not isinstance(rows,list) or (len(rows)!=len(plan) if completed else not 0<len(rows)<len(plan)):
        raise ValueError("invalid qualification session count")
    seen=set()
    for row,(stage,scene) in zip(rows,plan):
        if (not isinstance(row,dict) or row.get("stage")!=stage or row.get("scene")!=scene or
            row.get("numeric_pass") is not True or row.get("owner_visual_observation")!="no_anomaly_reported"):
            raise ValueError("invalid qualification prefix")
        session_id=row.get("session_id")
        if not isinstance(session_id,str) or session_id in seen:
            raise ValueError("duplicate or missing qualification session")
        seen.add(session_id)
        record=qualification_session_record(build,session_id,source,identity,stage,scene)
        if row.get("report")!=record or pre_dlaa_scene_gate(record,stage) is not None:
            raise ValueError("saved qualification evidence changed or failed")
    return rows


def load_pre_dlaa_resume(path,build,source,identity,installation):
    return load_pre_dlaa_evidence(path,build,source,identity,installation,completed=False)


def run_pre_dlaa_qualification(folder,build,project,*,resume=None):
    """Base-game A61 then A62 only; no DLC, NGX evaluation or publication."""
    if folder==build or folder in build.parents or build in folder.parents:
        raise ValueError("private build must be outside game folder")
    source=current_source_commit()
    output=build/("pre-dlaa-qualification-"+uuid.uuid4().hex+".json")
    installation=qualification_installation_binding(folder)
    summary={**qualification_scope_fields(),
             "source_commit":source,"installation_binding":installation,
             "sessions":[],"completed":False,
             "stop_reason":"preflight_failed","game_verified":False,
             "deployable":False,"activation_allowed":False,"gpu_jitter_verified":False}
    try:
        _,_,identity=trial_build_identity(build,source)
        summary["build_identity"]=identity
        if resume is not None:
            summary["stop_reason"]="resume_refused"
            require_closed()
            if matching_names(folder)&CONFLICTS:
                raise ValueError("remaining game DLL conflict")
            for name,expected in REQUIRED.items():
                if digest(folder/name)!=expected:
                    raise ValueError("original game binary changed")
            prefix=load_pre_dlaa_resume(resume,build,source,identity,installation)
            if input("Same PC, game data/DLC, graphics settings, driver and test conditions as prior sessions? [y/N] ").strip().lower()!="y":
                return False
            summary["sessions"]=prefix
        plan=qualification_plan()
        for index in range(len(summary["sessions"]),len(plan)):
            stage,scene=plan[index]
            summary["stop_reason"]="build_identity_changed"
            _,_,current=trial_build_identity(build,current_source_commit())
            if current!=identity:
                return False
            print("Qualification:",stage,scene,flush=True)
            summary["stop_reason"]="stage_interrupted"
            report=run(folder,build,project,campaign=scene,coverage_only=stage=="coverage_only",
                       jitter_only=stage=="jitter_only",expected_identity=identity)
            if report is None:
                summary["stop_reason"]="owner_cancelled";return False
            session_id=report.parent.name
            if report!=build/session_id/"trial-report.json" or any(row["session_id"]==session_id for row in summary["sessions"]):
                raise ValueError("unexpected qualification report location or reused session")
            record=qualification_session_record(build,session_id,source,identity,stage,scene)
            failure=pre_dlaa_scene_gate(record,stage)
            row={"stage":stage,"scene":scene,"session_id":session_id,"report":record,"numeric_pass":failure is None,
                 "owner_visual_observation":"not_confirmed"}
            summary["sessions"].append(row)
            if failure:
                summary["stop_reason"]=failure;return False
            require_closed()
            if matching_names(folder)&CONFLICTS:
                summary["stop_reason"]="remaining_conflict";return False
            if input("Requested scene tested without new visible anomaly? [y/N] ").strip().lower()!="y":
                summary["stop_reason"]="owner_visual_not_confirmed";return False
            row["owner_visual_observation"]="no_anomaly_reported"
            if index+1<len(plan) and input("Continue to the next scene? [Y/n] ").strip().lower()=="n":
                summary["stop_reason"]="owner_paused_after_validated_scene"
                return False
        summary["completed"]=True
        summary["stop_reason"]="base_A61_A62_numeric_and_owner_observation_complete"
        return True
    finally:
        exclusive_write(output,(json.dumps(summary,indent=2,allow_nan=False)+'\n').encode("utf-8"))
        print("Return only this A61/A62 qualification report:",output)


BASE_FUNCTIONAL_CHECKS=(
    ("base_3d_scenes","All seven base 3D scene types actually visited in this functional session; camera motion, foliage, water, vehicles and combat inspected?"),
    ("base_menus_map","Main/pause menus, map and HUD inspected, including return to gameplay without new artifacts?"),
    ("base_cinematics","An actual base cinematic and transition back to gameplay inspected without new artifacts?"),
    ("image_stability","No new ghosting, flicker, bands, broken geometry, lighting or image instability observed?"),
    ("display_and_exit","Native resolution and original AA Off retained, no unexpected display-mode change, no hang or abnormal exit?"),
)


def base_functional_gate(record):
    """Conservative numerical witness for one projection trial, not release."""
    return _base_projection_gate(record,resize_trial=False)


def base_resize_gate(record):
    """Independent functional fallback witness; not a normal A63 pass."""
    return _base_projection_gate(record,resize_trial=True)


def _base_projection_gate(record,*,resize_trial):
    if not isinstance(record,dict) or record.get("mode")!="projection":
        return "stage_mismatch"
    cleanup=record.get("cleanup")
    crash=record.get("application_crash_check")
    if (type(record.get("process_exit_code")) is not int or record["process_exit_code"]!=0 or
        not isinstance(cleanup,dict) or cleanup.get("retained")!=[] or
        not isinstance(cleanup.get("removed"),list) or any(not isinstance(n,str) for n in cleanup["removed"]) or
        sorted(cleanup["removed"])!=sorted(NAMES)):
        return "exit_or_rollback_failed"
    if (not isinstance(crash,dict) or crash.get("status")!="no_matching_event" or
        type(crash.get("matching_events")) is not int or crash["matching_events"]!=0):
        return "crash_check_failed"
    blockers=qualification_blockers(record)
    if blockers.get("status")!="sampled" or blockers.get("query_loss_mask") or blockers.get("raster_abort"):
        return "query_or_raster_evidence_failed"
    logs=record.get("logs")
    invalid=record.get("invalid_logs",[])
    required={"trial.ngx-progress.log","trial.ngx-trial.log","trial.ngx-host.log",
              "trial.ngx-eval.log","trial.ngx-compose.log","trial.ngx-camera-pair.log"}
    if not isinstance(logs,dict) or not isinstance(invalid,list) or any(not isinstance(x,str) or x in required for x in invalid):
        return "invalid_evidence_log"
    if parse_camera_pair(logs.get("trial.ngx-camera-pair.log"))["status"]!="unavailable":
        return "camera_pair_requires_review"
    markers=logs.get("trial.ngx-trial.log")
    host=logs.get("trial.ngx-host.log")
    if not qualification_marker_lines(markers) or not qualification_marker_lines(host):
        return "invalid_functional_markers"
    if any(x.startswith(("native_jitter_only_","native_projection_coverage_only ","native_viewport_geometry_submitted ")) for x in markers):
        return "unexpected_functional_mode_or_suspension"
    if resize_trial:
        if resize_observation(record).get("status")!="resize_return_and_selected_presents_observed":
            return "resize_recovery_witness_missing_or_invalid"
    elif ("trial.ngx-resize.log" in logs or "trial.ngx-resize.log" in invalid or
        any(x.startswith("fc4_ngx_trial_suspended_") for x in markers)):
        return "unexpected_functional_mode_or_suspension"
    if any(x.startswith(("host_qualification_no_sdk ","qualification_unexpected_")) for x in host):
        return "unexpected_functional_mode_or_suspension"
    # Explicitly correlate actual projection submission, composition and
    # Present join with the same owner; don't infer publication from a mode.
    witnesses=[]
    ordered=[]
    for name in ("native_geometry_submitted","native_dlaa_compose_submitted","native_dlaa_compose_present_join"):
        found=[x for x in markers if x.startswith(name+" ")]
        match=re.fullmatch(re.escape(name)+r" pid=(\d{1,10}) tid=(\d{1,10}) value=0x00000000",found[0]) if len(found)==1 else None
        if not match:
            return "functional_publication_witness_missing"
        witnesses.append(tuple(map(int,match.groups())))
        ordered.append(markers.index(found[0]))
    if len(set(witnesses))!=1:
        return "functional_publication_identity_mismatch"
    pid,tid=witnesses[0]
    if [x for x in host if x.startswith("host_ngx_start_return ")]!=[f"host_ngx_start_return pid={pid} tid={tid} value=0x00000000"]:
        return "functional_sdk_start_missing"
    # A joined image must follow actual geometry and composition, in
    # both functional acceptance modes. All counters are cumulative.
    if ordered!=sorted(ordered):
        return "functional_publication_witness_unordered"
    keys=("sample","present","jitter_ok","compose_ok","present_join")
    rows=strict_progress_rows(logs.get("trial.ngx-progress.log"),keys)
    if rows is None or any(row["present_join"]>min(row["present"],row["compose_ok"],row["jitter_ok"]) for row in rows):
        return "functional_progress_invalid"
    if any(after["present_join"]-before["present_join"]>after["present"]-before["present"]
           for before,after in zip(rows,rows[1:])):
        return "functional_progress_invalid"
    if resize_trial:
        suspension=f"fc4_ngx_trial_suspended_resize pid={pid} tid={tid} value=0x00000001"
        if [x for x in markers if x.startswith("fc4_ngx_trial_suspended_")]!=[suspension]:
            return "resize_owner_or_suspension_mismatch"
        # The process-lifetime marker list is in write order. Require
        # actual joined publication before suspension in this session.
        if ordered[-1]>=markers.index(suspension):
            return "resize_before_publication"
        if min(rows[-1][key] for key in keys[2:])<1:
            return "resize_publication_counters_missing"
    elif not sustained_projection_publication(record):
        return "sustained_projection_publication_missing"
    return None


def run_base_functional_handoff(folder,build,project,qualification):
    """Explicit A63 experiment after full A61/A62; never automatic promotion."""
    if folder==build or folder in build.parents or build in folder.parents:
        raise ValueError("private build must be outside game folder")
    source=current_source_commit()
    installation=qualification_installation_binding(folder)
    output=build/("base-functional-"+uuid.uuid4().hex+".json")
    summary={"schema":1,"scope":"private base A63 functional observation only",
             "source_commit":source,"installation_binding":installation,
             "pre_dlaa_session_ids":[],"session":None,"completed":False,
             "stop_reason":"preflight_failed","game_verified":False,
             "deployable":False,"activation_allowed":False,"dlc_verified":False,
             "model_verified":False,"gpu_jitter_verified":False,
             "owner_visual_checks":{key:"not_confirmed" for key,_ in BASE_FUNCTIONAL_CHECKS}}
    try:
        _,_,identity=trial_build_identity(build,source)
        summary["build_identity"]=identity
        require_closed()
        if matching_names(folder)&CONFLICTS:
            raise ValueError("remaining game DLL conflict")
        for name,expected in REQUIRED.items():
            if digest(folder/name)!=expected:
                raise ValueError("original game binary changed")
        summary["stop_reason"]="pre_dlaa_evidence_refused"
        rows=load_pre_dlaa_evidence(qualification,build,source,identity,installation,completed=True)
        summary["pre_dlaa_session_ids"]=[row["session_id"] for row in rows]
        summary["pre_dlaa_report"]=qualification.name
        summary["stop_reason"]="owner_conditions_not_confirmed"
        if input("Same PC, game data/DLC, graphics settings, driver and test conditions as A61/A62? [y/N] ").strip().lower()!="y":
            return False
        if input("Offline audit blockers reviewed/resolved for this exact build, proceed with private base-only A63 experiment? [y/N] ").strip().lower()!="y":
            return False
        print("A63: visit all seven base 3D scene types, main/pause menus, map and an actual cinematic; return to active gameplay for a sustained 600-Present publication window before exit. No DLC. Close on anomalies.",flush=True)
        summary["stop_reason"]="stage_interrupted"
        report=run(folder,build,project,campaign="main_campaign",projection_trial=True,expected_identity=identity)
        if report is None:
            summary["stop_reason"]="owner_cancelled";return False
        sid=report.parent.name
        if report!=build/sid/"trial-report.json" or sid in summary["pre_dlaa_session_ids"]:
            raise ValueError("unexpected or reused functional session")
        record=qualification_session_record(build,sid,source,identity,"projection","main_campaign")
        summary["session"]={"session_id":sid,"report":record,"numeric_pass":False}
        failure=base_functional_gate(record)
        if failure:
            summary["stop_reason"]=failure;return False
        summary["session"]["numeric_pass"]=True
        require_closed()
        if matching_names(folder)&CONFLICTS:
            summary["stop_reason"]="remaining_conflict";return False
        _,_,current=trial_build_identity(build,current_source_commit())
        if current!=identity:
            summary["stop_reason"]="build_identity_changed";return False
        for key,question in BASE_FUNCTIONAL_CHECKS:
            if input(question+" [y/N] ").strip().lower()!="y":
                summary["stop_reason"]="owner_visual_not_confirmed";return False
            summary["owner_visual_checks"][key]="no_anomaly_reported"
        summary["completed"]=True
        summary["stop_reason"]="base_functional_numeric_and_owner_observation_complete"
        return True
    finally:
        exclusive_write(output,(json.dumps(summary,indent=2,allow_nan=False)+'\n').encode("utf-8"))
        print("Return only this private A63 report:",output)



BASE_RESIZE_CHECKS=(
    ("before_resize","Active base gameplay with no new image anomaly before the deliberate resize?"),
    ("actual_extent_change","Did you actually change the game's display resolution once, and see the new resolution applied?"),
    ("native_recovery","After the change, did you return to active gameplay with stable image, motion, HUD and no new bands/ghosting/flicker?"),
    ("display_and_exit","AA remained Off, no unexpected display-mode change, hang or abnormal exit; no second resize?"),
)


def load_base_functional_evidence(path,build,source,identity,installation):
    """Revalidate complete A63 and its original A61/A62 evidence."""
    if path.parent.resolve()!=build or not re.fullmatch(r"base-functional-[0-9a-f]{32}\.json",path.name):
        raise ValueError("functional report must belong to this private build")
    saved=read_local_qualification_json(path,8*1024*1024)
    if (type(saved.get("schema")) is not int or saved["schema"]!=1 or
        saved.get("scope")!="private base A63 functional observation only" or
        saved.get("source_commit")!=source or saved.get("build_identity")!=identity or
        saved.get("installation_binding")!=installation or saved.get("completed") is not True or
        saved.get("stop_reason")!="base_functional_numeric_and_owner_observation_complete" or
        any(saved.get(k) is not False for k in ("game_verified","deployable","activation_allowed","dlc_verified","model_verified","gpu_jitter_verified")) or
        saved.get("owner_visual_checks")!={key:"no_anomaly_reported" for key,_ in BASE_FUNCTIONAL_CHECKS}):
        raise ValueError("functional evidence does not match purpose or build")
    pre=saved.get("pre_dlaa_report")
    if not isinstance(pre,str) or not re.fullmatch(r"pre-dlaa-qualification-[0-9a-f]{32}\.json",pre):
        raise ValueError("invalid functional prerequisite report name")
    rows=load_pre_dlaa_evidence(build/pre,build,source,identity,installation,completed=True)
    prior_ids=[row["session_id"] for row in rows]
    row=saved.get("session")
    if (saved.get("pre_dlaa_session_ids")!=prior_ids or not isinstance(row,dict) or
        row.get("numeric_pass") is not True or row.get("session_id") in prior_ids):
        raise ValueError("invalid or reused functional session")
    sid=row.get("session_id")
    record=qualification_session_record(build,sid,source,identity,"projection","main_campaign")
    if row.get("report")!=record or base_functional_gate(record) is not None:
        raise ValueError("functional evidence changed or failed")
    return prior_ids+[sid]


def run_base_resize_handoff(folder,build,project,functional):
    """One independent functional fallback trial after same-build A63."""
    if folder==build or folder in build.parents or build in folder.parents:
        raise ValueError("private build must be outside game folder")
    source=current_source_commit()
    installation=qualification_installation_binding(folder)
    output=build/("base-resize-"+uuid.uuid4().hex+".json")
    summary={"schema":1,"scope":"private base resize fallback observation only",
             "source_commit":source,"installation_binding":installation,
             "functional_report":functional.name,"prior_session_ids":[],"session":None,
             "completed":False,"stop_reason":"preflight_failed","game_verified":False,
             "deployable":False,"activation_allowed":False,"dlc_verified":False,
             "native_pixel_equivalence_verified":False,
             "owner_visual_checks":{key:"not_confirmed" for key,_ in BASE_RESIZE_CHECKS}}
    try:
        _,_,identity=trial_build_identity(build,source)
        summary["build_identity"]=identity
        require_closed()
        if matching_names(folder)&CONFLICTS:
            raise ValueError("remaining game DLL conflict")
        for name,expected in REQUIRED.items():
            if digest(folder/name)!=expected:
                raise ValueError("original game binary changed")
        summary["stop_reason"]="functional_evidence_refused"
        prior_ids=load_base_functional_evidence(functional,build,source,identity,installation)
        summary["prior_session_ids"]=prior_ids
        summary["stop_reason"]="owner_conditions_not_confirmed"
        if input("Same PC, game data/DLC, graphics settings and driver as completed A63, proceed with the independent resize fallback test? [y/N] ").strip().lower()!="y":
            return False
        summary["stop_reason"]="stage_interrupted"
        report=run(folder,build,project,campaign="main_campaign",projection_trial=True,
                   expected_identity=identity,resize_trial=True)
        if report is None:
            summary["stop_reason"]="owner_cancelled";return False
        sid=report.parent.name
        if report!=build/sid/"trial-report.json" or sid in prior_ids:
            raise ValueError("unexpected or reused resize session")
        record=qualification_session_record(build,sid,source,identity,"projection","main_campaign")
        summary["session"]={"session_id":sid,"report":record,"numeric_pass":False}
        failure=base_resize_gate(record)
        if failure:
            summary["stop_reason"]=failure;return False
        summary["session"]["numeric_pass"]=True
        require_closed()
        if matching_names(folder)&CONFLICTS:
            summary["stop_reason"]="remaining_conflict";return False
        _,_,current=trial_build_identity(build,current_source_commit())
        if current!=identity:
            summary["stop_reason"]="build_identity_changed";return False
        for key,question in BASE_RESIZE_CHECKS:
            if input(question+" [y/N] ").strip().lower()!="y":
                summary["stop_reason"]="owner_visual_not_confirmed";return False
            summary["owner_visual_checks"][key]="no_anomaly_reported"
        summary["completed"]=True
        summary["stop_reason"]="base_resize_numeric_and_owner_observation_complete"
        return True
    finally:
        exclusive_write(output,(json.dumps(summary,indent=2,allow_nan=False)+'\n').encode("utf-8"))
        print("Return only this private resize fallback report:",output)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action",choices=("run","uninstall"))
    parser.add_argument("game_bin",type=Path)
    parser.add_argument("--build",type=Path)
    parser.add_argument("--confirm-experimental",action="store_true")
    parser.add_argument("--resume",type=Path,help="resume only a deliberately paused A61/A62 report from the same local build")
    modes=parser.add_mutually_exclusive_group()
    modes.add_argument("--permissive-diagnostic",action="store_true",help="Private opt-in partial-raster camera-only base experiment; never qualify or release")
    modes.add_argument("--jitter-only",action="store_true",help="Stage B: 600 covered native frames, then bounded jitter-only experiment without evaluation")
    modes.add_argument("--coverage-only",action="store_true",help="Stage A: native projection preflight and seal; never arm jitter or publish DLAA")
    modes.add_argument("--evaluation-only",action="store_true",help="evaluate isolated unjittered inputs; keep native image")
    modes.add_argument("--viewport-trial",action="store_true",help="experimental shared viewport DLAA")
    modes.add_argument("--campaign-and-dlc",action="store_true",help="two separate viewport trials, campaign and Valley of the Yetis")
    modes.add_argument("--pre-dlaa-qualification",action="store_true",
                       help="Base-only A61/A62: seven active 3D scenes, 99% native coverage then bounded jitter-only; no DLC or NGX evaluation")
    modes.add_argument("--base-functional-from",type=Path,
                       help="A63 private base-only projection trial from complete matching A61/A62 evidence; no repeated numeric stages")
    modes.add_argument("--base-resize-from",type=Path,
                       help="independent base resize fallback test after complete matching A63; no repeated numeric stages")
    modes.add_argument("--base-dlaa-qualification",action="store_true",
                       help="historical experimental base sequence (95% coverage, not A61/A62 acceptance)")
    modes.add_argument("--projection-campaign-and-dlc",action="store_true",
                       help="native projection DLAA: main campaign first, DLC only after stable publication and rollback")
    args = parser.parse_args()
    if args.resume is not None and (args.action!="run" or not args.pre_dlaa_qualification):
        parser.error("--resume requires run --pre-dlaa-qualification")
    if os.name != "nt" or not args.confirm_experimental:
        parser.error("Windows and explicit --confirm-experimental required")
    if (args.campaign_and_dlc or args.projection_campaign_and_dlc or args.base_dlaa_qualification or args.pre_dlaa_qualification or args.base_functional_from is not None or args.base_resize_from is not None) and args.action != "run":
        parser.error("grouped functional trial requires run")
    try:
        folder = directory(args.game_bin)
        require_closed()
        if args.action == "uninstall":
            result = uninstall(folder)
            print(json.dumps(result,indent=2))
            return 2 if result["retained"] else 0
        if not args.build:
            parser.error("--build required for run")
        build = directory(args.build)
        project = input("Your own authorized NGX project GUID (same as isolated probe): ").strip()
        if args.pre_dlaa_qualification:
            return 0 if run_pre_dlaa_qualification(folder,build,project,resume=args.resume) else 2
        if args.base_functional_from is not None:
            return 0 if run_base_functional_handoff(folder,build,project,args.base_functional_from) else 2
        if args.base_resize_from is not None:
            return 0 if run_base_resize_handoff(folder,build,project,args.base_resize_from) else 2
        if args.base_dlaa_qualification:
            return 0 if run_base_qualification(folder,build,project) else 2
        if args.campaign_and_dlc or args.projection_campaign_and_dlc:
            return 0 if run_group(folder,build,project,projection_trial=args.projection_campaign_and_dlc) else 2
        run(folder,build,project,args.evaluation_only,args.viewport_trial,coverage_only=args.coverage_only,jitter_only=args.jitter_only,
            permissive_diagnostic=args.permissive_diagnostic,campaign='main_campaign' if args.permissive_diagnostic else None)
        return 0
    except (OSError,ValueError,subprocess.SubprocessError) as exc:
        print("Private trial stopped:",exc,file=sys.stderr)
        return 1

if __name__ == "__main__":
    sys.exit(main())
