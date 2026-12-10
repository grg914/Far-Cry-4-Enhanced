"""Private local FAT/DAT corpus audit. No shader bytecode or assembly is written.
All readable installed archives are inspected, not just shadersobj.fat.
Classification is static evidence, not actual pair/raster compatibility.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import sys

from camera_shader_audit import archive_resources, archive_index_diagnostic, inspector, MAX_ENTRY, MAX_CORPUS_ENTRY

MAX_SHADERS = 200000
MAX_LINE = 8 * 1024 * 1024
MAX_ARCHIVES = 2048
CLASSES = {"unknown", "tessellation_upstream_candidate", "primitive_2d_candidate",
           "tessellation_candidate", "invariant_material_candidate",
           "compensated_xy_material_candidate", "hash_dependent_material_candidate",
           "no_color_output_candidate", "hash_dependent_motion_candidate",
           "compute_not_raster", "camera_projection_candidate", "hash_dependent_camera_candidate",
           "camera_layout_unproven"}
UNPROVEN = {"unknown", "camera_layout_unproven"}
HASH_DEPENDENT = {x for x in CLASSES if x.startswith("hash_dependent_")}
STAGES = {"pixel":0, "vertex":1, "geometry":2, "hull":3, "domain":4, "compute":5}


def discover(root):
    # Case-insensitive suffix matching, including DLC directories. Explicit
    # archive inventory; does not infer which optional DLC are installed.
    candidates = sorted((p for p in root.rglob("*") if p.suffix.lower() == ".fat"), key=lambda p: str(p).lower())
    if not candidates or len(candidates)>MAX_ARCHIVES:
        raise ValueError("archive inventory limits")
    return candidates


def shaders(data):
    for row in inspector.inspect(data):
        start=int(row["file_offset"],16)
        raw=data[start:start+row["size"]]
        if len(raw)!=row["size"] or hashlib.sha256(raw).hexdigest()!=row["sha256"]:
            raise ValueError("container digest mismatch")
        yield row,raw


class Analyzer:
    def __init__(self,path):
        self.process=subprocess.Popen([str(path.resolve())],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL)
    def classify(self,row,raw):
        if len(raw)>16*1024*1024:
            return {"class":"unknown","reflection":False,"reason":"analyzer_size_limit"}
        self.process.stdin.write(struct.pack("<I",len(raw))+row["sha256"].encode("ascii")+raw)
        self.process.stdin.flush()
        line=self.process.stdout.readline(MAX_LINE+1)
        if not line or len(line)>MAX_LINE or not line.endswith(b"\n"):
            raise RuntimeError("analyzer protocol failure")
        result=json.loads(line)
        if not isinstance(result,dict) or result.get("class") not in CLASSES or type(result.get("reflection")) is not bool:
            raise ValueError("analyzer schema")
        if result["reflection"] and result.get("stage")!=STAGES.get(row["stage"],-1):
            raise ValueError("analyzer stage mismatch")
        return result
    def close(self):
        self.process.stdin.close()
        try:
            if self.process.wait(timeout=20)!=0:
                raise RuntimeError("analyzer failed")
        finally:
            self.process.stdout.close()
    def abort(self):
        if self.process.poll() is None:
            self.process.kill()
        self.process.wait()
        if not self.process.stdin.closed:
            self.process.stdin.close()
        if not self.process.stdout.closed:
            self.process.stdout.close()


def scan(root,analyzer,paths=None,progress=None,*,max_entry=MAX_ENTRY):
    entries,archives,errors={},[],[]
    for fat in discover(root) if paths is None else paths:
        relative=fat.relative_to(root).as_posix()
        if progress is not None:
            progress(relative)
        count=hits=0
        skipped=Counter()
        identities=set()
        try:
            if fat.is_symlink() or not fat.is_file() or fat.with_suffix(".dat").is_symlink():
                raise ValueError("unsupported archive path")
            options={"max_entry":max_entry} if max_entry!=MAX_ENTRY else {}
            for _,data in archive_resources(fat,on_entry_error=lambda reason:skipped.update([reason]),allow_subfat=True,**options):
                count+=1
                for row,raw in shaders(data):
                    sha=row["sha256"];hits+=1
                    identities.add(sha)
                    if sha not in entries:
                        if len(entries)>=MAX_SHADERS:
                            raise RuntimeError("corpus size limit")
                        meta=analyzer.classify(row,raw)
                        entries[sha]={"sha256":sha,"stage":row["stage"],"bytes":row["size"],"classification":meta,"archives":[]}
                    if entries[sha]["stage"]!=row["stage"]:
                        raise ValueError("inconsistent stage")
            status="incomplete" if skipped else "scanned"
            if skipped:
                errors.append({"archive":relative,"error":"entry_errors","reasons":dict(sorted(skipped.items()))})
        except (OSError,ValueError,struct.error) as exc:
            status="incomplete"
            error={"archive":relative,"error":type(exc).__name__}
            # Preserve fixed decoder failure messages (not OS paths or
            # arbitrary exception strings) for unreadable archive triage.
            if isinstance(exc,ValueError) and str(exc) in {
                "unsupported archive path","FAT size limit","unsupported FAT","invalid FAT entry","invalid FAT subarchive layout",
                "duplicate FAT identity","FAT entry outside DAT","unsupported FAT entry compression",
                "resource decompression failed","invalid LZO bounds","truncated LZO input",
                "LZO literal bounds","LZO length bounds","LZO match bounds",
                "invalid LZO end marker or output size","missing LZO end marker",
                "oversized FAT entry; incomplete inventory","truncated DAT","LZO decoded length mismatch",
                "container digest mismatch","inconsistent stage","analyzer schema","analyzer stage mismatch"}:
                error["reason"]=str(exc)
            errors.append(error)
        for sha in identities:
            if sha in entries:
                entries[sha]["archives"].append(relative)
        item={"archive":relative,"status":status,"resources_scanned":count,"shader_occurrences":hits,
              "unique_shaders":len(identities),"skipped_entries":sum(skipped.values()),
              "entry_error_reasons":dict(sorted(skipped.items()))}
        if status=="incomplete":
            try:
                item["index_diagnostic"]=archive_index_diagnostic(fat)
            except (OSError,ValueError,struct.error):
                item["index_diagnostic"]={"available":False}
        archives.append(item)
    rows=sorted(entries.values(),key=lambda x:x["sha256"])
    classes=Counter(x["classification"]["class"] for x in rows)
    unknown=sum(classes[k] for k in UNPROVEN)
    hash_count=sum(classes[k] for k in HASH_DEPENDENT)
    parity_count=sum(x["classification"].get("native_parity_structural_candidate") is True for x in rows)
    return {"schema":1,"scope":"private_installed_archive_shader_metadata",
            "archives":archives,"errors":errors,"complete_supported_archive_scan":paths is None and bool(archives) and not errors,
            "archive_scope":"all_installed_fat" if paths is None else "selected_archives_only",
            "entry_limit_bytes":max_entry,
            "selected_archives_scan_complete":bool(archives) and not errors,
            "installed_dlc_presence_verified":False,"engine_archive_precedence_verified":False,
            "unique_shaders":len(rows),"classes":dict(sorted(classes.items())),
            "unknown_or_unproven":unknown,"hash_dependent":hash_count,
            "native_parity_structural_candidates":parity_count,
            "candidate_classified_pct":round(100*(len(rows)-unknown)/len(rows),4) if rows else None,
            "unknown_sha256":[x["sha256"] for x in rows if x["classification"]["class"] in UNPROVEN],
            "runtime_pairs_verified":False,"raster_admission_verified":False,"activation_allowed":False,"shaders":rows}


def compare(previous,current):
    if previous.get("schema")!=1 or previous.get("scope")!=current["scope"]:
        raise ValueError("previous report schema")
    # Full vs partial comparison is descriptive only; never imply removals
    # when the archive scopes differ.
    same_archives={x["archive"] for x in previous.get("archives",[])}=={x["archive"] for x in current.get("archives",[])} and previous.get("archive_scope","all_installed_fat")==current.get("archive_scope","all_installed_fat")
    def table(report):
        rows=report["shaders"]
        if not isinstance(rows,list) or len(rows)>MAX_SHADERS:
            raise ValueError("previous report limits")
        result={}
        for row in rows:
            sha=row["sha256"];cls=row["classification"]["class"]
            if not re.fullmatch(r"[0-9a-f]{64}",sha) or sha in result or cls not in CLASSES:
                raise ValueError("invalid comparison row")
            result[sha]=cls
        return result
    before,after=table(previous),table(current)
    return {"previous_source_commit":previous.get("source_commit"),"same_archive_scope":same_archives,
            # A missing identity in an incomplete scan is not proof of
            # removal from the installed game or runtime.
            "absence_is_removal_proof":False,
            "both_scans_complete":previous.get("complete_supported_archive_scan") is True and current.get("complete_supported_archive_scan") is True,
            "added":sorted(after.keys()-before.keys()),"removed":sorted(before.keys()-after.keys()),
            "changed":[{"sha256":k,"before":before[k],"after":after[k]} for k in sorted(before.keys()&after.keys()) if before[k]!=after[k]]}


def read_blocker_identities(path):
    # The previous exact-disassembly report remains private. Import only
    # its bounded requested digest list, never its assembly or bytecode.
    with path.open("rb") as f:
        data=f.read(32*1024*1024+1)
    if len(data)>32*1024*1024:
        raise ValueError("blocker report size limit")
    report=json.loads(data)
    if not isinstance(report,dict) or report.get("scope")!="private_exact_temporal_disassembly":
        raise ValueError("expected exact-disassembly report")
    targets=report.get("requested_sha256")
    if not isinstance(targets,list) or not 1<=len(targets)<=520 or any(
            not isinstance(k,str) or not re.fullmatch(r"[0-9a-f]{64}",k) for k in targets) or len(set(targets))!=len(targets):
        raise ValueError("invalid requested digests")
    return sorted(targets)


def parity_output_shape(classification):
    # Exact full float MRT signature only. No inferred motion semantics.
    outputs=classification.get("outputs")
    if not isinstance(outputs,list) or len(outputs) not in (4,5):
        return "other_or_unavailable"
    if not all(isinstance(o,dict) and o.get("system")==64 and o.get("type")==3
               and o.get("mask")==15 and o.get("stream")==0 and
               type(o.get("index")) is int and o.get("index")==o.get("register") for o in outputs):
        return "other_or_unavailable"
    if sorted(o["index"] for o in outputs)!=list(range(len(outputs))):
        return "other_or_unavailable"
    return f"mrt{len(outputs)}_float4"


def compact_summary(report,targets=()):
    # Preserve the classification distinction: a parity candidate is
    # not runtime admission; no full reflection layout in this report.
    grouped={}
    selected=set(targets)
    matches=[]
    exceptions=[]
    for row in report["shaders"]:
        c=row["classification"]
        stage=row["stage"] or "unknown"
        group=grouped.setdefault(stage,{"total":0,"classes":Counter(),
            "material_refusals":Counter(),"dependency_failures":Counter(),"native_parity_candidates":0,
            "parity_attempts":0,"parity_failure_opcodes":Counter(),"unclassified_parity_output_shapes":Counter(),"unclassified_parity_refusals":Counter(),"parity_structured_loop_candidates":0,"parity_structured_branch_candidates":0,"parity_mrt4_chroma_sink_candidates":0,"parity_mrt4_buffer_candidates":0,"parity_mrt4_buffer_results":Counter(),"mixed_motion_current_isolated_candidates":0,"mixed_motion_previous_uv_candidates":0,"mixed_motion_strict_chroma_candidates":0,"mixed_motion_constant_zw_candidates":0,"mixed_motion_failure_opcodes":Counter()})
        group["total"]+=1
        group["classes"][c["class"]]+=1
        if c["class"] in HASH_DEPENDENT:
            size=c.get("native_parity_plain_runtime_candidate_bytes")
            if c["class"]=="hash_dependent_material_candidate" and type(size) is int and size in (96,192,272,304):
                status="plain_structural_replacement_candidate"
            elif c["class"]=="hash_dependent_material_candidate" and c.get("native_parity_chroma_sink") is True and c.get("native_parity_dither") is True:
                status="dither_live_binding_proof_required"
            elif c["class"]=="hash_dependent_motion_candidate" and c.get("mixed_motion_strict_chroma") is True:
                status="motion_producer_and_live_target_proof_required"
            else:
                status="exact_exception_still_required_or_unmeasured"
            exceptions.append({"sha256":row["sha256"],"stage":stage,"class":c["class"],"status":status})
        for source,key in (("material_refusal","material_refusals"),("dependency_failure","dependency_failures")):
            if source in c:
                group[key][str(c[source])]+=1
        group["native_parity_candidates"]+=int(c.get("native_parity_structural_candidate") is True)
        if c["class"] in UNPROVEN and c.get("native_parity_structural_candidate") is True:
            group["unclassified_parity_output_shapes"][parity_output_shape(c)]+=1
            reason=c.get("material_refusal")
            group["unclassified_parity_refusals"][str(reason) if type(reason) is int else "unavailable"]+=1
        group["parity_structured_loop_candidates"]+=int(
            c.get("native_parity_structural_candidate") is True and c.get("native_parity_structured_loop") is True)
        group["parity_structured_branch_candidates"]+=int(
            c.get("native_parity_structural_candidate") is True and c.get("native_parity_structured_branch") is True)
        if (c.get("native_parity_structural_candidate") is True and c.get("native_parity_chroma_sink") is True
                and parity_output_shape(c)=="mrt4_float4"):
            group["parity_mrt4_chroma_sink_candidates"]+=1
            proof=c.get("native_parity_chroma_buffers")
            reasons={0:"not_attempted",1:"passed",2:"descriptor",3:"resource",4:"material",5:"camera",6:"dither",7:"missing"}
            key=reasons.get(proof,"unavailable") if type(proof) is int else "unavailable"
            group["parity_mrt4_buffer_results"][key]+=1
            group["parity_mrt4_buffer_candidates"]+=int(key=="passed")
        group["mixed_motion_current_isolated_candidates"]+=int(c.get("mixed_motion_current_isolated") is True)
        group["mixed_motion_previous_uv_candidates"]+=int(
            c.get("mixed_motion_current_isolated") is True and c.get("mixed_motion_previous_uv") is True)
        group["mixed_motion_strict_chroma_candidates"]+=int(
            c.get("mixed_motion_current_isolated") is True and c.get("mixed_motion_previous_uv") is True
            and c.get("mixed_motion_strict_chroma") is True)
        group["mixed_motion_constant_zw_candidates"]+=int(c.get("mixed_motion_current_isolated") is True and c.get("mixed_motion_constant_zw") is True and c.get("mixed_motion_output_mask")==15)
        if c.get("mixed_motion_output_mask") in (3,15) and c.get("mixed_motion_current_isolated") is not True:
            group["mixed_motion_failure_opcodes"][c.get("mixed_motion_failure_opcode") or "unavailable"]+=1
        if c.get("native_parity_attempted") is True:
            group["parity_attempts"]+=1
            if c.get("native_parity_structural_candidate") is not True:
                group["parity_failure_opcodes"][c.get("native_parity_failure_opcode") or "unavailable"]+=1
        if row["sha256"] in selected:
            fields=("class","reflection","major","minor","camera_layout","generic_camera_rows","hash_dependent_camera_rows",
                    "dependency_failure","position_rows","other_rows","tessellation_reflection",
                    "material_generic","material_with_digest","material_refusal","material_refusal_with_digest",
                    "native_parity_structural_candidate","native_parity_attempted","native_parity_failure_line","native_parity_failure_opcode",
                    "native_parity_requires_single_sample","native_parity_centroid","native_parity_dither","native_parity_structured_loop","native_parity_structured_branch","native_parity_chroma_sink","native_parity_chroma_buffers","native_parity_plain_runtime_candidate_bytes","mixed_motion_current_isolated","mixed_motion_previous_uv","mixed_motion_strict_chroma","mixed_motion_output_mask","mixed_motion_constant_zw","mixed_motion_failure_line","mixed_motion_failure_opcode")
            matches.append({"sha256":row["sha256"],"stage":row["stage"],"bytes":row["bytes"],
                "classification":{k:c[k] for k in fields if k in c},"archives":row["archives"]})
    summary={k:v for k,v in report.items() if k not in ("shaders","unknown_sha256","comparison")}
    summary["scope"]="private_installed_archive_shader_summary"
    summary["by_stage"]=grouped
    summary["digest_exception_review"]={"counts":dict(sorted(Counter(x["status"] for x in exceptions).items())),
        "entries":sorted(exceptions,key=lambda x:x["sha256"]),"runtime_replacement_verified":False,
        "exceptions_removed":0}
    summary["requested_blockers"]=len(selected)
    summary["blocker_matches"]=matches
    summary["missing_blockers"]=sorted(selected-{x["sha256"] for x in matches})
    if "comparison" in report:
        d=report["comparison"]
        summary["comparison_counts"]={"previous_source_commit":d["previous_source_commit"],"same_archive_scope":d["same_archive_scope"],
            "absence_is_removal_proof":False,"both_scans_complete":d.get("both_scans_complete") is True,
            **{k:len(d[k]) for k in ("added","removed","changed")}}
    return summary


def clean_source_commit(repo):
    def git(*args):
        return subprocess.run(["git","-C",str(repo),*args],capture_output=True,text=True,check=True,timeout=30).stdout.strip()
    commit=git("rev-parse","HEAD")
    if not re.fullmatch(r"[0-9a-f]{40}",commit) or git("status","--porcelain","--untracked-files=no"):
        raise ValueError("expected clean tracked source")
    return commit


def analyzer_identity(path):
    if path.is_symlink() or not path.is_file():
        raise ValueError("expected regular analyzer executable")
    before=path.stat()
    if not 0<before.st_size<=256*1024*1024:
        raise ValueError("analyzer size limit")
    digest=hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda:stream.read(1024*1024),b""):
            digest.update(block)
    after=path.stat()
    if (before.st_size,before.st_mtime_ns,before.st_ino)!=(after.st_size,after.st_mtime_ns,after.st_ino):
        raise ValueError("analyzer changed during hashing")
    return {"sha256":digest.hexdigest(),"bytes":before.st_size}


def verify_scan_identity(repo,analyzer,commit,identity):
    if clean_source_commit(repo)!=commit or analyzer_identity(analyzer)!=identity:
        raise ValueError("source or analyzer changed during scan")


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--game",type=Path,required=True)
    p.add_argument("--analyzer",type=Path,required=True)
    p.add_argument("--output",type=Path,required=True)
    p.add_argument("--previous",type=Path)
    p.add_argument("--max-entry-mib",type=int,choices=(128,256,512),default=128,
                   help="opt-in bounded memory budget for large resources; use on a sufficiently provisioned PC")
    p.add_argument("--archive",action="append",help="relative FAT path; explicitly incomplete installation scope")
    p.add_argument("--summary",type=Path,help="write a separate compact metadata report for review")
    p.add_argument("--blockers",type=Path,help="optional earlier exact-disassembly report; use requested digests only")
    args=p.parse_args()
    repo=Path(__file__).resolve().parent.parent
    root=args.game.resolve()
    output=args.output.resolve()
    worker=None
    try:
        if not root.is_dir() or output.suffix.lower()!=".json" or output.exists() or repo in output.parents or root in output.parents:
            raise ValueError("output must be a new JSON outside game and repository")
        summary=args.summary.resolve() if args.summary else None
        if summary is not None and (summary==output or summary.suffix.lower()!=".json" or summary.exists()
                or repo in summary.parents or root in summary.parents):
            raise ValueError("summary must be a separate new JSON outside game and repository")
        if args.blockers and summary is None:
            raise ValueError("blocker comparison requires --summary")
        targets=read_blocker_identities(args.blockers) if args.blockers else []
        commit=clean_source_commit(repo)
        analyzer=args.analyzer.absolute()
        identity=analyzer_identity(analyzer)
        # The self-test establishes executable health, not source provenance.
        subprocess.run([str(analyzer),"--self-test"],check=True,timeout=60,
                       stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        verify_scan_identity(repo,analyzer,commit,identity)
        paths=None
        if args.archive:
            paths=[]
            for name in args.archive:
                path=Path(name)
                candidate=(root/path).resolve()
                if path.is_absolute() or ".." in path.parts or root not in candidate.parents or candidate.suffix.lower()!=".fat" or not candidate.is_file():
                    raise ValueError("invalid selected archive path")
                if candidate in paths:
                    raise ValueError("duplicate selected archive")
                paths.append(candidate)
            if len(paths)>MAX_ARCHIVES:
                raise ValueError("archive inventory limits")
        worker=Analyzer(analyzer)
        report=scan(root,worker,paths=paths,progress=lambda archive:print("Scanning:",archive,flush=True),
                    max_entry=args.max_entry_mib*1024*1024)
        worker.close();worker=None
        verify_scan_identity(repo,analyzer,commit,identity)
        report["source_commit"]=commit
        report["analyzer_sha256"]=identity["sha256"]
        report["analyzer_bytes"]=identity["bytes"]
        report["tracked_source_and_analyzer_match_at_scan_boundaries"]=True
        report["analyzer_self_test_passed"]=True
        # Matching boundary hashes do not prove that this binary was
        # compiled from HEAD or that no transient changes occurred.
        report["analyzer_source_match_verified"]=False
        if args.previous:
            with args.previous.open("rb") as f:
                previous=json.load(f)
            report["comparison"]=compare(previous,report)
        verify_scan_identity(repo,analyzer,commit,identity)
        with output.open("x",encoding="utf-8") as f:
            json.dump(report,f,indent=2,allow_nan=False);f.write("\n")
        if summary is not None:
            with summary.open("x",encoding="utf-8") as f:
                json.dump(compact_summary(report,targets),f,indent=2,allow_nan=False);f.write("\n")
            print("Compact summary:",summary)
        print("Archives:",len(report["archives"]),"Incomplete:",len(report["errors"]))
        print("Unique shaders:",report["unique_shaders"],"Unproven:",report["unknown_or_unproven"],"Hash-dependent:",report["hash_dependent"])
        print(output)
        return 0 if report["selected_archives_scan_complete"] and report["unique_shaders"] else 1
    except (OSError,ValueError,RuntimeError,subprocess.SubprocessError,KeyError,TypeError) as exc:
        print("Corpus audit failed: "+type(exc).__name__,file=sys.stderr)
        return 1
    finally:
        if worker is not None:
            worker.abort()


if __name__=="__main__":
    sys.exit(main())
