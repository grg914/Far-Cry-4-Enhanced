"""Compare an exact original water camera pair from a private trial report.
Read-only numerical diagnostics, not shader admission or game attestation.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import struct
import sys

from private_ngx_trial import parse_camera_pair, _CAMERA_PAIR_GROUPS

MAX_REPORT=4*1024*1024


def decode(words):
    # Trace uses uint32 hex words, not a stream of little-endian bytes.
    return [struct.unpack(">f",bytes.fromhex(word))[0] for word in words]


def dot(a,b):
    return math.fsum(x*y for x,y in zip(a,b))


def fit_column(reference,w,candidate,extent,sign):
    # Fit candidate = scale * reference + shift * W. Orthogonalize
    # against W first; a collinear/zero basis is not identifiable.
    ww=dot(w,w)
    rr=dot(reference,reference)
    if not ww or not rr:
        return None
    rw=dot(reference,w)/ww
    orthogonal=[x-rw*y for x,y in zip(reference,w)]
    oo=dot(orthogonal,orthogonal)
    if oo<=rr*1e-12:
        return None
    scale=dot(candidate,orthogonal)/oo
    shift=dot([x-scale*y for x,y in zip(candidate,reference)],w)/ww
    residual=max(abs(z-scale*x-shift*y) for x,y,z in zip(reference,w,candidate))
    pure_shift=dot([z-x for x,z in zip(reference,candidate)],w)/ww
    pure_residual=max(abs(z-x-pure_shift*y) for x,y,z in zip(reference,w,candidate))
    return {"scale_fit":scale,"ndc_shift_fit":shift,
            "pixel_shift_fit":sign*extent*.5*shift,"max_coefficient_residual":residual,
            "pure_shift_pixel_fit":sign*extent*.5*pure_shift,
            "pure_shift_max_coefficient_residual":pure_residual}


def analyze(record):
    if not isinstance(record,dict) or record.get("schema")!=1:
        raise ValueError("expected private trial report")
    source=record.get("source_commit")
    logs=record.get("logs")
    if not isinstance(source,str) or not re.fullmatch(r"[0-9a-f]{40}",source) or not isinstance(logs,dict):
        raise ValueError("invalid source identity")
    pair=parse_camera_pair(logs.get("trial.ngx-camera-pair.log"))
    result={"schema":1,"scope":"original_camera_pair_numeric_diagnostic",
            "source_commit":source,"status":pair["status"],"activation_allowed":False,
            "raster_equivalence_verified":False,"game_verified":False}
    if pair["status"]!="captured":
        return result
    result.update({k:pair[k] for k in ("interval","reference_ordinal","candidate_ordinal",
        "candidate_upload","width","height","reference_vs","reference_ps","candidate_vs","candidate_ps","reference_kind")})
    raw=pair["words"]
    ref={k:decode(v) for k,v in raw["reference"].items()}
    cand={k:decode(v) for k,v in raw["candidate"].items()}
    groups={}
    all_finite=True
    for offset,count in _CAMERA_PAIR_GROUPS.items():
        key=str(offset);a,b=ref[key],cand[key]
        nonfinite=[offset+i for i in range(count) if not (math.isfinite(a[i]) and math.isfinite(b[i]))]
        all_finite=all_finite and not nonfinite
        groups[key]={"bit_different_word_indices":[offset+i for i in range(count)
                      if raw["reference"][key][i]!=raw["candidate"][key][i]],
                     "numeric_different_word_indices":[offset+i for i in range(count)
                      if i+offset not in nonfinite and a[i]!=b[i]],
                     "nonfinite_word_indices":nonfinite,
                     "max_absolute_difference":None if nonfinite else max(abs(x-y) for x,y in zip(a,b))}
    result["groups"]=groups
    if not all_finite:
        result["status"]="nonfinite_words"
        return result
    w,h=pair["width"],pair["height"]
    if any(values["208"][:2]!=[float(w),float(h)] for values in (ref,cand)):
        result["status"]="viewport_extent_mismatch"
        return result
    # FC4 original matrices are column-major, four contiguous words
    # per clip component. Report coefficient fits, not a pixel bound.
    a,b=ref["176"],cand["176"]
    result["combined"]={"zw_numerically_equal":a[8:]==b[8:],
        "x":fit_column(a[:4],a[12:],b[:4],w,1),
        "y":fit_column(a[4:8],a[12:],b[4:8],h,-1)}
    result["standalone_focal_ratio"]={
        "x":cand["120"][0]/ref["120"][0] if ref["120"][0] else None,
        "y":cand["120"][5]/ref["120"][5] if ref["120"][5] else None}
    result["status"]="compared"
    return result


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("report",type=Path)
    args=p.parse_args()
    try:
        with args.report.open("rb") as f:
            data=f.read(MAX_REPORT+1)
        if not 0<len(data)<=MAX_REPORT:
            raise ValueError("report size")
        result=analyze(json.loads(data))
        result["report_sha256"]=hashlib.sha256(data).hexdigest()
        print(json.dumps(result,indent=2,allow_nan=False))
        return 0 if result["status"]=="compared" else 1
    except (OSError,ValueError,TypeError,KeyError,OverflowError,RecursionError) as exc:
        print("Camera pair analysis failed: "+type(exc).__name__,file=sys.stderr)
        return 1


if __name__=="__main__":
    sys.exit(main())
