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

from private_ngx_trial import summarize_trial_progress, sustained_coverage_preflight
from projection_blocking_audit import report_targets

SCENES = ("base_day", "base_night_weather", "base_interiors", "base_vehicles",
          "base_water", "base_combat", "base_cinematics", "base_menus_map",
          "base_minigames", "valley_of_the_yetis", "escape_from_durgesh",
          "hurk_missions")
MAX_SESSION = 2 * 1024 * 1024
TARGET = 99
SHA = re.compile(r"[0-9a-f]{64}")
NO_MUTATION = ("jitter_ok","jitter_rejected","depth_route","motion_captured","compose_attempt","compose_ok","present_join")


def read_json(path,limit):
    with path.open("rb") as f:
        data=f.read(limit+1)
    if len(data)>limit:
        raise ValueError("input limit")
    return json.loads(data),hashlib.sha256(data).hexdigest()


def aggregate(sessions, corpus=None):
    source=None
    seen=set()
    counts={}
    unknown_union=set()
    observed_union=set()
    pair_counts=Counter()
    overflow=0
    no_trace=0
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
        summary=summarize_trial_progress(logs.get("trial.ngx-progress.log"))
        t=summary.get("totals",{})
        if any(t.get(k)!=0 for k in NO_MUTATION):
            raise ValueError("missing or inconsistent native-only counters")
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
