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

from private_ngx_trial import strict_progress_rows, sustained_coverage_preflight, observer_aggregate_status
from projection_blocking_audit import report_targets

SCENES = ("base_day", "base_night_weather", "base_interiors", "base_vehicles",
          "base_water", "base_combat", "base_cinematics", "base_menus_map",
          "base_minigames", "valley_of_the_yetis", "escape_from_durgesh",
          "hurk_missions")
MAX_SESSION = 8 * 1024 * 1024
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
    status=observer_aggregate_status(lines,512,raster=True,census=True)
    if status["status"] not in ("accounted_snapshot","overflow"):
        raise ValueError("invalid pair census snapshot")
    present,total,overflow=(status[k] for k in ("present","total","overflow"))
    terminal=status["terminal_dispositions"]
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
        if any(row[k] and not SHA.fullmatch(row[k]) for k in ("vs","ps")) or int(row["stage"]) not in (range(5,15) if terminal else range(5,8)) or not re.fullmatch(r"\d{1,20}",row["count"]):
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
    return result,overflow,terminal


def rank_pairs(refusals, census, metadata, quality):
    """Separate refusal events, observed draws, and successful preflights.

    Legacy stage 6 is an additional validate-only observation, not another draw.
    Versioned terminal rows count one captured draw; never merge their
    semantics with legacy rows or infer coverage from pair frequencies.
    Refusal VS can be a final GS/DS identity, whereas census VS is the
    upstream VS. Exact digest joins are diagnostic, never proof of pairing
    or a denominator for an acceptance rate.
    """
    observed=Counter()
    validated=Counter()
    opaque=Counter()
    terminal_counts={}
    for key,n in census.items():
        scene,vs,ps,version,stage,state,*_=key
        if state.split(",")[0]!="1":
            continue  # selected main-depth observations only
        pair=(scene,vs,ps)
        if version=='terminal':
            terminal_counts.setdefault(pair,Counter())[stage]+=n
            if stage=='6':validated[pair]+=n
            # Opaque draws may be exempted, so no claim about total
            # ordinary vs opaque origin from terminal states alone.
        else:
            target={'5':observed,'6':validated,'7':opaque}[stage]
            target[pair]+=n
    totals=Counter()
    stages={}
    for (scene,vs,ps,stage),n in refusals.items():
        totals[scene,vs,ps]+=n
        stages.setdefault((scene,vs,ps),Counter())[stage]+=n

    def shader_class(sha):
        if not sha:
            return "identity_unavailable"
        if metadata is None:
            return "corpus_not_supplied"
        if sha not in metadata:
            return "absent_from_corpus"
        return metadata[sha]

    ranked={}
    for scene in SCENES:
        if scene not in quality:
            continue
        q=quality[scene]
        pairs=sorted((key for key in totals if key[0]==scene),
                     key=lambda key:(-totals[key],key[1],key[2]))
        count=sum(totals[k] for k in pairs)
        denominator=count+q["refusal_overflow"]
        cumulative=0
        rows=[]
        for key in pairs:
            _,vs,ps=key
            n=totals[key]
            cumulative+=n
            rows.append({"vs":vs,"ps":ps,"refusal_events":n,
                         "refusal_stages":dict(sorted(stages[key].items())),
                         "vs_class":shader_class(vs),"ps_class":shader_class(ps),
                         "selected_ordinary_draw_observations":observed[key],
                         "selected_opaque_draw_observations":opaque[key],
                         "selected_successful_preflight_observations":validated[key],
                         "selected_terminal_dispositions":dict(sorted(terminal_counts.get(key,{}).items())),
                         "known_refusal_share_pct":round(100*n/denominator,4) if denominator else None,
                         "cumulative_known_refusal_share_pct":round(100*cumulative/denominator,4) if denominator else None})
        ranked[scene]={"refusal_events_retained":count,
                       "refusal_events_unretained":q["refusal_overflow"],
                       "selected_ordinary_draw_observations":sum(n for k,n in observed.items() if k[0]==scene),
                       "selected_opaque_draw_observations":sum(n for k,n in opaque.items() if k[0]==scene),
                       "selected_successful_preflight_observations":sum(n for k,n in validated.items() if k[0]==scene),
                       "selected_terminal_dispositions":dict(sorted(sum((v for k,v in terminal_counts.items() if k[0]==scene),Counter()).items())),
                       "quality":q,"ranking":rows,
                       "acceptance_rate_verified":False,"frame_impact_verified":False}
    return ranked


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
    scene_refusals=Counter()
    quality={}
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
        q=quality.setdefault(scene,{"sessions":0,"sessions_without_refusal_trace":0,
            "sessions_without_census":0,"refusal_overflow":0,"census_overflow":0,
            "refusal_snapshots_behind_progress":0,"census_snapshots_behind_progress":0,
            "terminal_census_sessions":0,"legacy_census_sessions":0})
        q["sessions"]+=1
        census=logs.get("trial.ngx-pairs.log")
        if census:
            entries,dropped,terminal=census_rows(census)
            version="terminal" if terminal else "legacy"
            q[version+"_census_sessions"]+=1
            census_overflow+=dropped
            q["census_overflow"]+=dropped
            census_present=int(census[0].split()[0].split("=")[1])
            q["census_snapshots_behind_progress"]+=int(census_present<present)
            for row,n in entries:
                census_pairs[(scene,row["vs"],row["ps"],version,row["stage"],row["state"],*(row[f"slot{i}"] for i in range(9)))]+=n
                census_ids.update(row[k] for k in ("vs","ps") if row[k])
        else:
            census_missing+=1
            q["sessions_without_census"]+=1
        rows=logs.get("trial.ngx-refusals.log")
        if not rows:
            no_trace+=1
            q["sessions_without_refusal_trace"]+=1
            continue
        _,targets,evidence=report_targets(record,allow_empty=True)
        observed_union.update(targets)
        overflow+=evidence["overflow"]
        q["refusal_overflow"]+=evidence["overflow"]
        q["refusal_snapshots_behind_progress"]+=int(evidence["present"]<present)
        for row in rows[1:]:
            fields=dict(x.split("=",1) for x in row.split())
            n=int(fields["count"])
            pair_counts[(fields["vs"],fields["ps"],fields["stage"])]+=n
            scene_refusals[(scene,fields["vs"],fields["ps"],fields["stage"])]+=n
    if not source:
        raise ValueError("no sessions")
    census_absent=None
    metadata=None
    if corpus is not None:
        if corpus.get("scope")!="private_installed_archive_shader_metadata" or corpus.get("source_commit")!=source:
            raise ValueError("corpus and trial source mismatch")
        known=set()
        metadata={}
        for row in corpus["shaders"]:
            sha=row["sha256"]
            if not SHA.fullmatch(sha) or sha in known:
                raise ValueError("invalid corpus identity")
            known.add(sha)
            cls=row.get("classification",{})
            value=cls.get("class") if isinstance(cls,dict) else None
            metadata[sha]=value if isinstance(value,str) and value else "classification_unavailable"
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
            "census_pairs":[{"scene":k[0],"vs":k[1],"ps":k[2],"census_version":k[3],"stage":int(k[4]),"state":k[5],
                              "slots":list(k[6:]),"count":n} for k,n in sorted(census_pairs.items())],
            "refusal_priority_by_scene":rank_pairs(scene_refusals,census_pairs,metadata,quality),
            "ranking_semantics":"sampled_refusal_events_not_unique_draws_or_failed_frames",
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
        # The owner's full metadata corpus is already near 512 MiB.
        # Accept an explicitly bounded larger report; no original bytecode.
        corpus=read_json(args.corpus,1024*1024*1024)[0] if args.corpus else None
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
