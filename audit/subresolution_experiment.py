"""Stage independent profile hypotheses and compare real diagnostic geometry. No game writes."""
import argparse
import copy
import hashlib
import json
from pathlib import Path
import re
import xml.etree.ElementTree as ET
from analyze_runtime_report import analyze, target

LIMIT = 2_000_000
ROOT_FIELDS = ("EnableSubResolution", "SubResolutionX", "SubResolutionY")
def bounded(path, limit=LIMIT):
    with Path(path).open("rb") as f:
        raw=f.read(limit+1)
    if len(raw)>limit:
        raise ValueError("input too large")
    return raw

def parse_profile(raw):
    if b"<!" in raw or b"\0" in raw:
        raise ValueError("unsupported XML")
    root=ET.fromstring(raw)
    rs=root.findall("RenderProfile")
    qs=root.findall("RenderProfile/CustomQuality/quality")
    if root.tag!="GamerProfile" or len(rs)!=1 or len(qs)!=1:
        raise ValueError("ambiguous profile structure")
    return root,rs[0],qs[0]

def dims(node):
    values=[node.get(k) for k in ("ResolutionX","ResolutionY")]
    if not all(v and re.fullmatch(r"[0-9]{1,5}",v) and 1<=int(v)<=16384 for v in values):
        raise ValueError("invalid resolution fields")
    return tuple(map(int,values))

def variants(raw,w,h):
    original,r,q=parse_profile(raw)
    ow,oh=dims(r)
    old_quality=dims(q)
    if type(w) is not int or type(h) is not int or not (64<=w<ow and 64<=h<oh and w*oh==h*ow):
        raise ValueError("request must be smaller with exactly the same aspect")
    if r.get("Quality")!="custom" or q.get("id")!="custom":
        raise ValueError("custom quality profile required")
    if any(k in r.attrib for k in ROOT_FIELDS):
        raise ValueError("existing root subresolution fields; inspect manually")
    if old_quality==(w,h):
        raise ValueError("quality-field variant would be identical")
    result={"baseline":raw}
    for mode in ("quality_fields","experimental_root_fields"):
        root=copy.deepcopy(original)
        nr=root.find("RenderProfile");nq=nr.find("CustomQuality/quality")
        if mode=="quality_fields":
            nq.set("ResolutionX",str(w));nq.set("ResolutionY",str(h))
        else:
            nr.set("EnableSubResolution","1");nr.set("SubResolutionX",str(w));nr.set("SubResolutionY",str(h))
        result[mode]=ET.tostring(root,encoding="utf-8")
    return result,{"schema":1,"display_request":[ow,oh],"original_quality_fields":list(old_quality),
                   "test_request":[w,h],"original_fov":r.get("FOVScaleFactor"),
                   "original_aa":r.get("AntiAliasingMode"),
                   "engine_control_verified":False,"activation_allowed":False}

def stage(profile,output,w,h):
    files,manifest=variants(bounded(profile),w,h)
    output=Path(output)
    output.mkdir(exist_ok=False)
    manifest["variants"]={}
    for name,raw in files.items():
        folder=output/name
        folder.mkdir()
        (folder/"GamerProfile.xml").write_bytes(raw)
        manifest["variants"][name]={"sha256":hashlib.sha256(raw).hexdigest(),
                                    "relative_path":name+"/GamerProfile.xml"}
    (output/"experiment.json").write_text(json.dumps(manifest,indent=2)+"\n",encoding="utf-8")
    return manifest

def observations(report,audited):
    # Validate the existing diagnostic schema/provenance before using fields.
    analyze(report,audited)
    result={}
    for f in report["frames"]:
        d=f.get("draw")
        if f["match"]!=1 or not d or not d["elements"] or not d["instances"]:
            continue
        motion,scene=(target(f["inputs"][i]) for i in (0,2))
        display=target(f["backbuffer"])
        if any(not all(t) or t[2]!=1 for t in (motion,scene,display)) or motion[:2]!=scene[:2]:
            continue
        result.setdefault(f["sha256"],[]).append((motion,scene,display))
    return result

def compare(baseline,trial,audited,requested):
    if not isinstance(requested,(list,tuple)) or len(requested)!=2 or any(type(x) is not int or not 64<=x<=16384 for x in requested):
        raise ValueError("invalid requested extent")
    a,b=observations(baseline,audited),observations(trial,audited)
    rows=[]
    for sha in sorted(a.keys()&b.keys()):
        # Never choose a favorable sample from an inconsistent sequence.
        av,bv=set(a[sha]),set(b[sha])
        row={"sha256":sha,"baseline_observations":len(a[sha]),"trial_observations":len(b[sha])}
        if len(av)!=1 or len(bv)!=1:
            row["status"]="ambiguous_geometry"
        else:
            am,asc,ad=next(iter(av));bm,bsc,bd=next(iter(bv))
            row.update(baseline_scene=list(asc[:2]),trial_scene=list(bsc[:2]),
                       baseline_display=list(ad[:2]),trial_display=list(bd[:2]))
            if ad!=bd:
                row["status"]="display_changed"
            elif am[2:]!=bm[2:] or asc[2:]!=bsc[2:]:
                row["status"]="input_formats_changed"
            elif tuple(requested)==bsc[:2] and asc[:2]!=bsc[:2] and bsc[0]<bd[0] and bsc[1]<bd[1] and bsc[0]*bd[1]==bsc[1]*bd[0]:
                row["status"]="requested_extent_observed"
            elif asc[:2]==bsc[:2]:
                row["status"]="unchanged"
            else:
                row["status"]="other_extent_change"
        rows.append(row)
    return {"schema":1,"matched_shaders":rows,"matching_extent_candidates":sum(x["status"]=="requested_extent_observed" for x in rows),
            "engine_control_verified":False,"profile_application_verified":False,"activation_allowed":False}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    sub=p.add_subparsers(dest="action",required=True)
    a=sub.add_parser("stage");a.add_argument("profile",type=Path);a.add_argument("output",type=Path)
    b=sub.add_parser("compare");b.add_argument("baseline",type=Path);b.add_argument("trial",type=Path)
    for q in (a,b):
        q.add_argument("--width",type=int,required=True);q.add_argument("--height",type=int,required=True)
    try:
        args=p.parse_args()
        if args.action=="stage":
            result=stage(args.profile,args.output,args.width,args.height)
        else:
            reg=json.loads(bounded(Path(__file__).with_name("temporal-constants.json"),65536))
            result=compare(json.loads(bounded(args.baseline,65536)),json.loads(bounded(args.trial,65536)),
                           {e["sha256"] for e in reg},(args.width,args.height))
        print(json.dumps(result,indent=2))
    except (OSError,ValueError,ET.ParseError,KeyError,TypeError) as e:
        p.error(str(e))

if __name__=="__main__":
    main()
