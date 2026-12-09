"""Private offline extraction of the exact blockers in the 00a77f4 live report.

No game launch, DLL injection, compilation, original bytecode export or upload.
Keep the resulting original disassembly JSON private; never commit it.
"""
import argparse
import json
import re
from pathlib import Path
import sys

from camera_shader_audit import archive_resources, native_temporal_disassembly

SOURCE_COMMIT = "00a77f4aeab033a57ebcc4cf14daa06f30849489"
TARGETS = {
    "131e8014d9cadc879a8360604a022d6f3ff441398b16f7c5ce7c4120bf49073c": ("projection_refusal_vs", "vertex"),
    "89dc982887cfe6bb1f73fef0e83fcbbc8316cd425065619e2b138c87db881ba0": ("projection_refusal_ps", "pixel"),
    "31a3fd5f8aa119c92642c051b527710e5567214ee615e78df358dbfaf63197dd": ("material_refusal_vs", "vertex"),
    "f20a17bae73ec31e6daa728faa2dbd1b21d858ac682202f3d9adaaba1c7d425c": ("material_refusal_ps", "pixel"),
    "31398f781a2ca6b5ec0c7b3ae765c08e783578e189bdc57a2dcf0746255521ff": ("unregistered_vs", "vertex"),
}


# Exact bit layout from DuniaProjectionWitness::describeMismatch.
# Masks mean unequal OR nonfinite, never a magnitude or a cause.
_CAMERA_GROUPS = (("projection",120,16),("inverse_projection",88,16),
    ("combined",176,16),("previous_combined",192,16),("viewport",208,6),
    ("origin",32,3),("prior_origin",36,3),("view",140,16),("inverse_view",104,16))
_CAMERA_MARKER = re.compile(
    r"cw_p([0-9a-f]{4})_i([0-9a-f]{4})_c([0-9a-f]{4})_t([0-9a-f]{4})"
    r"_v([0-9a-f]{2})_o([0-9a-f])_r([0-9a-f])_w([0-9a-f]{4})_n([0-9a-f]{4})"
    r"_f([01])_vs_([0-9a-f]{64}|)_ps_([0-9a-f]{64}|)"
    r" pid=\d{1,10} tid=\d{1,10} value=0x[0-9a-fA-F]{8}")


def camera_witness_examples(logs):
    """Interpret sampled mismatch masks without claiming camera equivalence."""
    rows=logs.get("trial.ngx-jitter.log",[])
    if not isinstance(rows,list) or len(rows)>32:
        raise ValueError("invalid camera witness trace")
    examples=[]
    for row in rows:
        if not isinstance(row,str) or len(row)>256:
            raise ValueError("invalid camera witness line")
        if not row.startswith("cw_"):
            continue
        m=_CAMERA_MARKER.fullmatch(row)
        if not m:
            raise ValueError("malformed camera witness marker")
        masks={name:int(raw,16) for (name,_,_),raw in zip(_CAMERA_GROUPS,m.groups()[:9])}
        words={}
        for name,base,count in _CAMERA_GROUPS:
            if masks[name]>>count:
                raise ValueError("camera witness mask out of range")
            words[name]=[base+i for i in range(count) if masks[name]&(1<<i)]
        temporal=m.group(10)=="1"
        combined=masks["combined"]
        # Focal-only standalone changes are NOT equivalent to equal
        # combined XY, and an XY-only difference does not prove jitter.
        if masks["viewport"] or masks["origin"] or masks["view"] or masks["inverse_view"]:
            category="viewport_origin_or_view_difference"
        elif combined&0xff00 or masks["projection"]&~0x21:
            category="depth_w_or_other_projection_difference"
        elif combined&0xff:
            category="combined_xy_difference"
        elif masks["projection"] or masks["inverse_projection"]:
            category="standalone_projection_or_inverse_difference"
        elif masks["previous_combined"] or masks["prior_origin"]:
            category="previous_only_difference"
        else:
            category="no_mask_difference"
        examples.append({"vs":m.group(11),"ps":m.group(12),"temporal_consumer":temporal,
            "category":category,"masks":masks,"differing_word_indices":words,
            "combined_xy_difference":bool(combined&0xff),
            "combined_zw_difference":bool(combined&0xff00),
            "equivalence_proven":False})
    return examples


def report_targets(record, *, allow_empty=False):
    """Read only bounded exact identities from an actual trial report.
    Refusal counts are sampled observations; old trials stopped at the first blocker.
    Stages 3/4 describe vertex and other pre-callback classification misses.
    """
    if not isinstance(record, dict) or record.get("schema") != 1 or record.get("mode") not in ("coverage_only", "projection"):
        raise ValueError("expected projection trial report")
    source = record.get("source_commit")
    logs = record.get("logs")
    if not isinstance(source, str) or not re.fullmatch(r"[0-9a-f]{40}", source) or not isinstance(logs, dict):
        raise ValueError("invalid trial identity")
    rows = logs.get("trial.ngx-refusals.log")
    markers = logs.get("trial.ngx-trial.log")
    if not isinstance(rows, list) or not 1 <= len(rows) <= 513 or not isinstance(markers, list) or len(markers) > 32:
        raise ValueError("missing or oversized refusal trace")
    header = re.fullmatch(r"present=(\d{1,20}) total=(\d{1,20}) overflow=(\d{1,20})", rows[0]) if isinstance(rows[0],str) else None
    if not header:
        raise ValueError("invalid refusal header")
    present,total,overflow=map(int,header.groups())
    if max(present,total,overflow)>2**64-1 or overflow>total:
        raise ValueError("invalid refusal totals")
    pattern = re.compile(r"vs=([0-9a-f]{64}|) ps=([0-9a-f]{64}|) class=(\d{1,3}) depthOnly=([01]) material=([01]) materialReason=(\d{1,2}) materialRefusal=([A-Za-z]+) hr=(0x[0-9a-fA-F]{8}) stage=([01234]) count=(\d{1,20})")
    current = re.compile(r"vs=([0-9a-f]{64}|) ps=([0-9a-f]{64}|) class=(\d{1,3}) vertexReason=([0-6]) vertexReasonName=([a-z_]+) depthOnly=([01]) material=([01]) materialReason=(\d{1,2}) materialRefusal=([A-Za-z]+) hr=(0x[0-9a-f]{8}) stage=([0-6]) reason=([a-z_]+) count=(\d{1,20})")
    vertex_names=("none","missing_shader","unregistered","layout","dependency_analysis","missing_projection_rows","additional_rows")
    stage_names=("callback_hresult","forbidden_submit","raster_commit","vertex_unregistered","candidate_rejected","frame_identity","raster_witness")
    version=None
    targets,counts = {},{}
    seen=set()
    observed=0
    def add(sha,stage,count):
        if not sha:
            return
        if sha in targets and targets[sha][1]!=stage:
            raise ValueError("conflicting shader stages")
        targets[sha]=(stage+"_"+sha[:12],stage)
        counts[sha]=counts.get(sha,0)+count
    for row in rows[1:]:
        if not isinstance(row,str) or len(row)>=384:
            raise ValueError("invalid refusal entry")
        match=current.fullmatch(row)
        kind="current" if match else "legacy"
        if not match:
            match=pattern.fullmatch(row)
        if not match or version not in (None,kind):
            raise ValueError("invalid or mixed refusal entry")
        version=kind
        if kind=="current" and (match.group(5)!=vertex_names[int(match.group(4))] or
                                 match.group(12)!=stage_names[int(match.group(11))]):
            raise ValueError("inconsistent refusal reason")
        vs,ps,*_,count=match.groups()
        key=match.groups()[:-1]
        n=int(count)
        if key in seen or not 0<n<=2**64-1:
            raise ValueError("duplicate/invalid refusal count")
        seen.add(key)
        observed+=n
        add(vs,"vertex",n)
        add(ps,"pixel",n)
    if observed+overflow!=total:
        raise ValueError("inconsistent refusal totals")
    for marker in markers:
        if not isinstance(marker,str) or len(marker)>256:
            raise ValueError("invalid trial marker")
        match=re.fullmatch(r"rejected_vs_reason_\d+_sha_([0-9a-f]{64}) pid=\d+ tid=\d+ value=0x[0-9a-fA-F]{8}",marker)
        if match:
            add(match.group(1),"vertex",0)
    examples=camera_witness_examples(logs)
    for example in examples:
        add(example["vs"],"vertex",0)
        add(example["ps"],"pixel",0)
    if (not targets and not allow_empty) or len(targets)>1120:
        raise ValueError("invalid target count")
    return source,targets,{"present":present,"total":total,"overflow":overflow,
        "sampled_refusal_counts_by_shader":counts,"camera_witness_examples":examples,"refusal_format":version}


def extract(fat, record=None):
    source,targets,evidence=(SOURCE_COMMIT,TARGETS,None) if record is None else report_targets(record)
    report = native_temporal_disassembly(archive_resources(fat), targets=targets)
    report["source_trial_commit"] = source
    report["requested_sha256"] = sorted(targets)
    if evidence is not None:
        report["refusal_evidence"]=evidence
    return report


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--fat", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--report", type=Path, help="extract all sampled exact blockers from a private projection trial JSON")
    args = p.parse_args()
    if (args.fat.suffix.lower() != ".fat" or args.output.suffix.lower() != ".json"
            or args.output.exists() or args.output.resolve() in
            (args.fat.resolve(), args.fat.with_suffix(".dat").resolve())):
        p.error("choose a separate new JSON and original FAT/DAT pair")
    try:
        record=None
        if args.report is not None:
            if args.report.is_symlink() or not 0<args.report.stat().st_size<=8*1024*1024 or args.report.resolve()==args.output.resolve():
                raise ValueError("invalid source report")
            record=json.loads(args.report.read_text(encoding="utf-8-sig"))
        report = extract(args.fat,record)
        with args.output.open("x", encoding="utf-8") as f:
            json.dump(report, f, indent=2, allow_nan=False)
            f.write("\n")
    except (OSError, ValueError, RuntimeError) as exc:
        p.error("offline extraction failed: " + type(exc).__name__)
    print(args.output)
    print("Exact matches:", len(report["matches"]), "/", len(report["requested_sha256"]))
    print("Unmatched:", ", ".join(report["unmatched"]) or "none")
    return 1 if report["unmatched"] or any(m["status"] != "ready" for m in report["matches"]) else 0


if __name__ == "__main__":
    sys.exit(main())
