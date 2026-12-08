"""Aggregate owner-labelled native-only coverage sessions, without game execution.
Scene labels describe the owner's session, not automatic scene detection.
The reported ratio is sampled selected main-draw Presents only.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import sys

from private_ngx_trial import strict_progress_rows, sustained_coverage_preflight
from projection_blocking_audit import report_targets

SCENES = ("base_day", "base_night_weather", "base_interiors", "base_vehicles",
          "base_water", "base_combat", "base_cinematics", "base_menus_map",
          "base_minigames", "valley_of_the_yetis", "escape_from_durgesh",
          "hurk_missions")
MAX_SESSION = 4 * 1024 * 1024
TARGET = 99
SHA = re.compile(r"[0-9a-f]{64}")
NO_MUTATION = ("jitter_ok","jitter_rejected","depth_route","motion_captured","compose_attempt","compose_ok","present_join")


def read_json(path,limit):
    with path.open("rb") as f:
        data=f.read(limit+1)
    if len(data)>limit:
        raise ValueError("input limit")
    return json.loads(data),hashlib.sha256(data).hexdigest()


def census_rows(lines):
    """Strict bounded parser of sampled raster census, no raw addresses."""
    if not isinstance(lines,list) or not 1<=len(lines)<=513:
        raise ValueError("invalid pair census")
    header=re.fullmatch(r"present=(\d{1,20}) total=(\d{1,20}) overflow=(\d{1,20})",lines[0])
    if not header:
        raise ValueError("pair census header")
    present,total,overflow=map(int,header.groups())
    if max(present,total,overflow)>2**64-1 or overflow>total:
        raise ValueError("pair census totals")
    keys=["vs","ps","stage","count","state"]+[f"slot{i}" for i in range(9)]
    result=[];seen=set()
    for line in lines[1:]:
        if not isinstance(line,str) or len(line)>2048:
            raise ValueError("pair census row")
        parts=[x.split("=",1) for x in line.split()]
        if len(parts)!=len(keys) or any(len(x)!=2 for x in parts) or [x[0] for x in parts]!=keys:
            raise ValueError("pair census fields")
        row=dict(parts)
        if any(row[k] and not SHA.fullmatch(row[k]) for k in ("vs","ps")) or row["stage"] not in ("5","6","7") or not re.fullmatch(r"\d{1,20}",row["count"]):
            raise ValueError("pair census identity")
        count=int(row["count"])
        if not 0<count<=2**64-1:
            raise ValueError("pair census count")
        for k in keys[4:]:
            nums=row[k].split(",")
            if len(nums)!=(15 if k=="state" else 12) or any(not re.fullmatch(r"\d{1,10}",v) or int(v)>2**32-1 for v in nums):
                raise ValueError("pair census raster metadata")
        key=tuple(row[k] for k in keys if k!="count")
        if key in seen:
            raise ValueError("duplicate pair census row")
        seen.add(key)
        result.append((row,count))
    if sum(n for _,n in result)+overflow!=total:
        raise ValueError("pair census inconsistent total")
    return result,overflow


def aggregate(sessions, corpus=None):
    source=None
    seen=set()
    counts={}
    unknown_union=set()
    observed_union=set()
    pair_counts=Counter()
    overflow=0
    no_trace=0
    census_missing=0
    census_overflow=0
    census_pairs=Counter()
    census_ids=set()
    for scene,record,digest in sessions:
        if scene not in SCENES or digest in seen or not SHA.fullmatch(digest):
            raise ValueError("invalid scene or duplicate session")
        seen.add(digest)
        if record.get("schema")!=1 or record.get("mode")!="coverage_only":
            raise ValueError("expected coverage-only report")
        commit=record.get("source_commit")
        if not isinstance(commit,str) or not re.fullmatch(r"[0-9a-f]{40}",commit) or source not in (None,commit):
            raise ValueError("mixed or invalid source commits")
        source=commit
        logs=record.get("logs",{})
        markers=logs.get("trial.ngx-trial.log",[])
        if not any(isinstance(x,str) and re.fullmatch(r"native_projection_coverage_only pid=\d+ tid=\d+ value=0x00000000",x) for x in markers):
            raise ValueError("missing native-only runtime witness")
        keys=("sample","present","coverage_scene_present","coverage_sealed_present")+NO_MUTATION
        progress=strict_progress_rows(logs.get("trial.ngx-progress.log"),keys)
        if progress is None or any(any(row[k] for k in NO_MUTATION) or
            not 0<=row["coverage_sealed_present"]<=row["coverage_scene_present"]<=row["present"]
            for row in progress):
            raise ValueError("missing or inconsistent native-only counters")
        t=progress[-1]
        present=t.get("present",-1)
        observed=t.get("coverage_scene_present",-1)
        sealed=t.get("coverage_sealed_present",-1)
        if not 0<=sealed<=observed<=present:
            raise ValueError("inconsistent coverage counters")
        # No assertion about profile rollback or scene labelling. Crashes,
        # missing crash telemetry and abnormal exit are separately flagged.
        clean=record.get("process_exit_code")==0 and record.get("application_crash_check",{}).get("status")=="no_matching_event"
        data=counts.setdefault(scene,{"present":0,"scene_present":0,"sealed":0,"sessions":0,
                                     "numeric_600_pass_sessions":0,"clean_exit_no_crash_sessions":0})
        data["present"]+=present
        data["scene_present"]+=observed
        data["sealed"]+=sealed
        data["sessions"]+=1
        data["numeric_600_pass_sessions"]+=int(sustained_coverage_preflight(record))
        data["clean_exit_no_crash_sessions"]+=int(clean)
        census=logs.get("trial.ngx-pairs.log")
        if census:
            entries,dropped=census_rows(census)
            census_overflow+=dropped
            for row,n in entries:
                census_pairs[(scene,row["vs"],row["ps"],row["stage"],row["state"],*(row[f"slot{i}"] for i in range(9)))]+=n
                census_ids.update(row[k] for k in ("vs","ps") if row[k])
        else:
            census_missing+=1
        rows=logs.get("trial.ngx-refusals.log")
        if not rows:
            no_trace+=1
            continue
        _,targets,evidence=report_targets(record)
        observed_union.update(targets)
        overflow+=evidence["overflow"]
        for row in rows[1:]:
            fields=dict(x.split("=",1) for x in row.split())
            pair_counts[(fields["vs"],fields["ps"],fields["stage"])]+=int(fields["count"])
    if not source:
        raise ValueError("no sessions")
    census_absent=None
    if corpus is not None:
        if corpus.get("scope")!="private_installed_archive_shader_metadata" or corpus.get("source_commit")!=source:
            raise ValueError("corpus and trial source mismatch")
        known=set()
        for row in corpus["shaders"]:
            sha=row["sha256"]
            if not SHA.fullmatch(sha) or sha in known:
                raise ValueError("invalid corpus identity")
            known.add(sha)
        unknown_union=observed_union-known
        census_absent=sorted(census_ids-known)
    scenes={}
    for scene in SCENES:
        if scene not in counts:
            scenes[scene]={"status":"not_tested"}
            continue
        data=counts[scene]
        n,k=data["scene_present"],data["sealed"]
        data["sealed_pct"]=round(100*k/n,4) if n else None
        # A 99% scene-level target does not permit a partially covered
        # individual image, and excludes non-observed scene intervals.
        data["target_met_numeric"]=n>=600 and k*100>=n*TARGET and data["clean_exit_no_crash_sessions"]==data["sessions"]
        data["status"]="sampled" if n else "no_observed_scene"
        scenes[scene]=data
    return {"schema":1,"scope":"native_only_owner_labelled_scene_campaign","source_commit":source,
            "target_pct":TARGET,"scenes":scenes,"session_count":len(seen),
            "refused_shader_union":sorted(observed_union),
            "refused_shaders_absent_from_corpus":sorted(unknown_union) if corpus is not None else None,
            "refusal_pairs":[{"vs":v,"ps":p,"stage":int(s),"count":n} for (v,p,s),n in sorted(pair_counts.items())],
            "refusal_overflow":overflow,"sessions_without_refusal_trace":no_trace,
            "census_shader_union":sorted(census_ids),"census_shaders_absent_from_corpus":census_absent,
            "census_overflow":census_overflow,"sessions_without_census":census_missing,
            "census_pairs":[{"scene":k[0],"vs":k[1],"ps":k[2],"stage":int(k[3]),"state":k[4],
                              "slots":list(k[5:]),"count":n} for k,n in sorted(census_pairs.items())],
            "all_pairs_observed":False,"automatic_scene_detection":False,"verified_in_game":False,
            "activation_allowed":False}


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--session",action="append",required=True,metavar="SCENE=REPORT")
    parser.add_argument("--corpus",type=Path)
    parser.add_argument("--output",type=Path,required=True)
    args=parser.parse_args()
    try:
        if len(args.session)>128 or args.output.suffix.lower()!=".json":
            raise ValueError("campaign limits")
        sessions=[]
        for item in args.session:
            scene,sep,path=item.partition("=")
            if not sep:
                raise ValueError("scene label required")
            report,digest=read_json(Path(path),MAX_SESSION)
            sessions.append((scene,report,digest))
        corpus=read_json(args.corpus,512*1024*1024)[0] if args.corpus else None
        result=aggregate(sessions,corpus)
        repo=Path(__file__).resolve().parent.parent
        if repo in args.output.resolve().parents:
            raise ValueError("private report must remain outside repository")
        with args.output.open("x",encoding="utf-8") as f:
            json.dump(result,f,indent=2,allow_nan=False);f.write("\n")
        print(args.output)
        return 0
    except (OSError,ValueError,TypeError,KeyError,RuntimeError) as exc:
        print("Campaign audit failed: "+type(exc).__name__,file=sys.stderr)
        return 1


if __name__=="__main__":
    sys.exit(main())
