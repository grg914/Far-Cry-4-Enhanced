"""Bounded camera sidecar analysis. Projection candidates only, no activation."""
import csv
import io
import math
import re
import struct

COLUMNS=("sha256","command_ordinal","interval","slot","offset","storage","buffer_bytes",
         "first_constant","constant_count","state","viewport_x","viewport_y","viewport_w",
         "viewport_h","min_depth","max_depth","words_hex")
def number(s,lo,hi):
    if not re.fullmatch(r"[0-9]{1,20}",s) or not lo<=int(s)<=hi:
        raise ValueError("invalid camera integer")
    return int(s)
def finite(s):
    v=float(s)
    if not math.isfinite(v):
        raise ValueError("nonfinite viewport")
    return v
def transpose(m):
    return [list(x) for x in zip(*m)]
def candidate(m,viewport):
    # Positive-view-Z, clip.w=Z, finite perspective. No inference of matrix use.
    if not all(math.isfinite(v) for row in m for v in row):
        return None
    if any(abs(m[i][j])>1e-6 for i,j in ((0,1),(0,2),(0,3),(1,0),(1,2),(1,3),(3,0),(3,1),(3,3))) or abs(m[2][3]-1)>1e-6:
        return None
    sx,sy,A,B=m[0][0],m[1][1],m[2][2],m[3][2]
    if sx<=0 or sy<=0:return None
    if A>1 and B<0:
        n=-B/A;f=-B/(A-1);reverse=False
    elif A<0 and B>0:
        n=B/(1-A);f=-B/A;reverse=True
    else:return None
    if not 1e-6<=n<f<=1e9:return None
    return {"near_candidate":n,"far_candidate":f,"reversed_z_candidate":reverse,
            "vertical_fov_rad_candidate":2*math.atan(1/sy),"aspect_candidate":sy/sx,
            "center_offset_pixels_candidate":[m[2][0]*viewport[2]/2,-m[2][1]*viewport[3]/2],
            "viewport_aspect_matches":abs((sy/sx)/(viewport[2]/viewport[3])-1)<=.01,
            "projection_coefficients":[sx,sy,A,B]}
def analyze_camera_inventory(path,analysis):
    if not path.is_file():return None
    with path.open("rb") as f:raw=f.read(16385)
    if len(raw)>16384:raise ValueError("camera inventory too large")
    reader=csv.reader(io.StringIO(raw.decode("ascii"),newline=""),strict=True)
    if tuple(next(reader,()))!=COLUMNS:raise ValueError("invalid camera header")
    rows=[];last=0;last_interval=0;seen=set();counts={}
    for r in reader:
        if len(rows)>=8 or len(r)!=len(COLUMNS) or not re.fullmatch(r"[0-9a-f]{64}",r[0]):
            raise ValueError("invalid camera row")
        sha=r[0];ordinal=number(r[1],1,2**64-1);interval=number(r[2],1,2**32-1)
        slot=number(r[3],0,13);offset=number(r[4],0,65472);storage=number(r[5],2,3)
        size=number(r[6],64,65536);first=number(r[7],0,4095);count=number(r[8],4,4096)
        state=number(r[9],2,4)
        if ordinal<=last or interval<last_interval or (interval,sha) in seen:
            raise ValueError("inconsistent camera chronology")
        last=ordinal;last_interval=interval;seen.add((interval,sha))
        counts[interval]=counts.get(interval,0)+1
        if counts[interval]>2 or offset%16 or size%16 or first*16+offset+64>size or offset+64>count*16:
            raise ValueError("invalid camera range or budget")
        vp=[finite(x) for x in r[10:16]]
        if not (64<=vp[2]<=32768 and 64<=vp[3]<=32768 and vp[4:]==[0,1]):
            raise ValueError("invalid camera viewport")
        if state==3 and not re.fullmatch(r"[0-9a-f]{128}",r[16]) or state!=3 and r[16]:
            raise ValueError("inconsistent camera readback")
        hypotheses=[]
        if state==3:
            v=[struct.unpack("<f",struct.pack("<I",int(r[16][i:i+8],16)))[0] for i in range(0,128,8)]
            matrix=[v[i:i+4] for i in range(0,16,4)]
            if storage==3:matrix=transpose(matrix)
            for orientation,m in (("row_vector",matrix),("column_vector",transpose(matrix))):
                result=candidate(m,vp)
                if result is not None:hypotheses.append({"orientation":orientation,**result})
        rows.append({"sha256":sha,"command_ordinal":ordinal,"interval":interval,
                     "slot":slot,"offset":offset,"storage":storage,"buffer_bytes":size,
                     "first_constant":first,"constant_count":count,"state":state,"viewport":vp,
                     "projection_candidates":hypotheses,
                     "nearby_temporal_observations":[i for i,f in enumerate(analysis["frames"])
                         if f.get("presentation_interval")==interval and f.get("command_ordinal") is not None
                         and ordinal<=f["command_ordinal"]],"main_camera_verified":False})
    leads=[]
    for j,b in enumerate(rows):
        for i,a in enumerate(rows[:j]):
            if a["interval"]==b["interval"] or any(a[k]!=b[k] for k in ("sha256","slot","offset","storage","viewport")):continue
            for x in a["projection_candidates"]:
                for y in b["projection_candidates"]:
                    if x["orientation"]!=y["orientation"] or not x["viewport_aspect_matches"] or not y["viewport_aspect_matches"]:continue
                    if not all(math.isclose(u,v,rel_tol=1e-5,abs_tol=1e-8) for u,v in zip(x["projection_coefficients"],y["projection_coefficients"])):continue
                    delta=[v-u for u,v in zip(x["center_offset_pixels_candidate"],y["center_offset_pixels_candidate"])]
                    if 1e-4<max(map(abs,delta))<=1.0001:
                        leads.append({"first":i,"second":j,"orientation":x["orientation"],"relative_offset_pixels":delta,
                                      "absolute_jitter_verified":False})
    return {"samples":rows,"relative_jitter_leads":leads,"main_camera_verified":False,
            "same_frame_provenance_verified":False,"activation_allowed":False}
