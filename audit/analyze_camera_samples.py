"""Bounded camera sidecar analysis. Projection candidates only, no activation."""
import csv
import io
import math
import re
import struct

COLUMNS=("sha256","command_ordinal","interval","slot","offset","storage","buffer_bytes",
         "first_constant","constant_count","state","viewport_x","viewport_y","viewport_w",
         "viewport_h","min_depth","max_depth","words_hex")
EXTRA_NAMES=("inverse_projection","view_rotation_projection","previous_view_rotation_projection")
EXTENDED_COLUMNS=COLUMNS+tuple(f"{prefix}_{suffix}" for prefix in ("inv","viewrot","previous") for suffix in ("offset","storage","words_hex"))
IDENTITY_COLUMNS=EXTENDED_COLUMNS+('scene_consumer_ordinal',)
VIEWPORT_COLUMNS=IDENTITY_COLUMNS+('viewport_count','viewport_index')
LAYOUT_COLUMNS=VIEWPORT_COLUMNS+('layout_kind','used_mask')
SELECTION_COLUMNS=LAYOUT_COLUMNS+('viewport_selection',)
DEPTH_COLUMNS=SELECTION_COLUMNS+('depth_width','depth_height','depth_format','depth_samples','depth_consumer_ordinal')
def decode_matrix(words,storage):
    if not re.fullmatch(r"[0-9a-f]{128}",words):raise ValueError("invalid matrix words")
    v=[struct.unpack("<f",struct.pack("<I",int(words[i:i+8],16)))[0] for i in range(0,128,8)]
    m=[v[i:i+4] for i in range(0,16,4)]
    return transpose(m) if storage==3 else m
def inverse_residual(a,b):
    if not all(math.isfinite(v) for m in (a,b) for row in m for v in row):return None
    # Check both multiplication orders; no inference of semantic use.
    return max(abs(sum(x[i][k]*y[k][j] for k in range(4))-(i==j))
               for x,y in ((a,b),(b,a)) for i in range(4) for j in range(4))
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
    # Finite perspective with clip.w=+Z or -Z. No inference of matrix use.
    if not all(math.isfinite(v) for row in m for v in row):
        return None
    if any(abs(m[i][j])>1e-6 for i,j in ((0,1),(0,2),(0,3),(1,0),(1,2),(1,3),(3,0),(3,1),(3,3))) or abs(abs(m[2][3])-1)>1e-6:
        return None
    sx,sy,rawA,B=m[0][0],m[1][1],m[2][2],m[3][2]
    sign=1 if m[2][3]>0 else -1
    A=sign*rawA # view distance is positive, clip.w=distance
    if sx<=0 or sy<=0:return None
    if A>1 and B<0:
        n=-B/A;f=-B/(A-1);reverse=False
    elif A<0 and B>0:
        n=B/(1-A);f=-B/A;reverse=True
    else:return None
    if not 1e-6<=n<f<=1e9:return None
    return {"near_candidate":n,"far_candidate":f,"reversed_z_candidate":reverse,
            "vertical_fov_rad_candidate":2*math.atan(1/sy),"aspect_candidate":sy/sx,
            "view_z_sign_candidate":sign,
            "center_offset_pixels_candidate":[sign*m[2][0]*viewport[2]/2,-sign*m[2][1]*viewport[3]/2],
            "viewport_aspect_matches":abs((sy/sx)/(viewport[2]/viewport[3])-1)<=.01,
            "projection_coefficients":[sx,sy,A,B]}

def rotation_lead(inverse,viewrot,orientation):
    # Reflection storage has already been decoded. Normalize to row vectors.
    # A rotation-only candidate must have an affine homogeneous row/column,
    # orthonormal axes and positive determinant. No position is inferred.
    if orientation=="column_vector":inverse,viewrot=transpose(inverse),transpose(viewrot)
    if not all(math.isfinite(v) and abs(v)<=1e12 for m in (inverse,viewrot) for row in m for v in row):return None
    q=[[sum(viewrot[i][k]*inverse[k][j] for k in range(4)) for j in range(4)] for i in range(4)]
    affine=max([abs(q[i][3]) for i in range(3)]+[abs(q[3][i]) for i in range(3)]+[abs(q[3][3]-1)])
    a,b,c=q[:3]
    det=a[0]*(b[1]*c[2]-b[2]*c[1])-a[1]*(b[0]*c[2]-b[2]*c[0])+a[2]*(b[0]*c[1]-b[1]*c[0])
    err=max(abs(sum(q[i][k]*q[j][k] for k in range(3))-(i==j)) for i in range(3) for j in range(3))
    return {"affine_error":affine,"orthonormal_error":err,"determinant":det,"rotation_only_consistent":max(affine,err,abs(det-1))<=1e-4,"camera_position_verified":False}
def geometry_links(rows,frames):
    """Join submitted draws only by observed interval, order and extent.
    Equal geometry is not evidence that two passes use the same camera."""
    links=[]
    for i,c in enumerate(rows):
        vp=c["viewport"]
        if c["state"]!=3 or c.get("viewport_selection",0)!=0 or not any(p["viewport_aspect_matches"] for p in c["projection_candidates"]):
            continue
        for j in c["nearby_temporal_observations"]:
            f=frames[j]
            scene=f.get("scene")
            draw=f.get("draw")
            if f.get("match")!=1 or not isinstance(draw,dict) or not draw.get("nonempty_submission"):
                continue
            if f.get("motion_scene_geometry") not in ("native_size","smaller_candidate"):
                continue
            if not scene or len(scene)!=2 or vp[:4]!=[0,0,*scene]:continue
            links.append({"camera_index":i,"observation_index":j,
                          "command_distance":f["command_ordinal"]-c["command_ordinal"],
                          "scene_extent":scene,"inverse_consistent_candidate":c["inverse_consistent_candidate"],
                          "same_camera_verified":False})
    return sorted(links,key=lambda x:(not x["inverse_consistent_candidate"],x["command_distance"],x["camera_index"],x["observation_index"]))
def analyze_camera_inventory(path,analysis):
    if not path.is_file():return None
    with path.open("rb") as f:raw=f.read(16385)
    if len(raw)>16384:raise ValueError("camera inventory too large")
    reader=csv.reader(io.StringIO(raw.decode("ascii"),newline=""),strict=True)
    header=tuple(next(reader,()))
    if header not in (COLUMNS,EXTENDED_COLUMNS,IDENTITY_COLUMNS,VIEWPORT_COLUMNS,LAYOUT_COLUMNS,SELECTION_COLUMNS,DEPTH_COLUMNS):raise ValueError("invalid camera header")
    rows=[];matrices=[];last=0;last_interval=0;seen=set();counts={}
    for r in reader:
        if len(rows)>=8 or len(r)!=len(header) or not re.fullmatch(r"[0-9a-f]{64}",r[0]):
            raise ValueError("invalid camera row")
        sha=r[0];ordinal=number(r[1],1,2**64-1);interval=number(r[2],1,2**32-1)
        slot=number(r[3],0,13);offset=number(r[4],0,65472);storage=number(r[5],2,3)
        size=number(r[6],64,65536);first=number(r[7],0,4095);count=number(r[8],4,4096)
        state=number(r[9],2,4)
        if ordinal<=last or interval<last_interval:
            raise ValueError("inconsistent camera chronology")
        last=ordinal;last_interval=interval
        counts[interval]=counts.get(interval,0)+1
        if counts[interval]>2 or offset%16 or size%16 or first*16+offset+64>size or offset+64>count*16:
            raise ValueError("invalid camera range or budget")
        vp=[finite(x) for x in r[10:16]]
        selection=number(r[31],0,2) if header in (SELECTION_COLUMNS,DEPTH_COLUMNS) else 0
        if selection==2:
            if vp!=[0]*6:raise ValueError("invalid absent viewport")
        elif not (64<=vp[2]<=32768 and 64<=vp[3]<=32768 and 0<=vp[4]<=vp[5]<=1 and (selection==1 or vp[4:]==[0,1])):
            raise ValueError("invalid camera viewport")
        key=(interval,sha,tuple(vp)) if header in (IDENTITY_COLUMNS,VIEWPORT_COLUMNS,LAYOUT_COLUMNS,SELECTION_COLUMNS,DEPTH_COLUMNS) else (interval,sha)
        if key in seen:raise ValueError("duplicate camera observation")
        seen.add(key)
        consumer=number(r[26],0,2**64-1) if header in (IDENTITY_COLUMNS,VIEWPORT_COLUMNS,LAYOUT_COLUMNS,SELECTION_COLUMNS,DEPTH_COLUMNS) else 0
        vp_count=number(r[27],0 if selection==2 else 1,16) if header in (VIEWPORT_COLUMNS,LAYOUT_COLUMNS,SELECTION_COLUMNS,DEPTH_COLUMNS) else 1
        vp_index=number(r[28],0,max(0,vp_count-1)) if header in (VIEWPORT_COLUMNS,LAYOUT_COLUMNS,SELECTION_COLUMNS,DEPTH_COLUMNS) else 0
        if consumer and (vp_count!=1 or selection!=0):raise ValueError("multi-viewport sample cannot claim identity link")
        if consumer and consumer<=ordinal:raise ValueError("invalid camera consumer order")
        if state==3 and not re.fullmatch(r"[0-9a-f]{128}",r[16]) or state!=3 and r[16]:
            raise ValueError("inconsistent camera readback")
        depth=[number(x,0,65536) for x in r[32:36]] if header==DEPTH_COLUMNS else [0]*4
        depth_consumer=number(r[36],0,2**64-1) if header==DEPTH_COLUMNS else 0
        if depth!=[0]*4 and not (64<=depth[0]<=16384 and 64<=depth[1]<=16384 and depth[2:]==[19,1]):raise ValueError('invalid focused depth descriptor')
        if depth_consumer and (depth==[0]*4 or depth_consumer<=ordinal):raise ValueError('invalid depth identity order')
        hypotheses=[];extra={};decoded={};ranges=[(offset,offset+64)]
        matrix=decode_matrix(r[16],storage) if state==3 else None
        if header in (EXTENDED_COLUMNS,IDENTITY_COLUMNS,VIEWPORT_COLUMNS,LAYOUT_COLUMNS,SELECTION_COLUMNS,DEPTH_COLUMNS):
            for i,label in enumerate(EXTRA_NAMES):
                off=number(r[17+i*3],0,65472);st=number(r[18+i*3],0,3);words=r[19+i*3]
                if st==0:
                    if off or words:raise ValueError("absent optional matrix has data")
                    continue
                if st not in (2,3) or off%16 or first*16+off+64>size or off+64>count*16 or any(off<b and a<off+64 for a,b in ranges):
                    raise ValueError("invalid optional matrix range")
                ranges.append((off,off+64))
                if state==3:decoded[label]=decode_matrix(words,st)
                elif words:raise ValueError("unready optional matrix has data")
                extra[label]={"offset":off,"storage":st,"readback_ready":state==3}
        layout_kind=number(r[29],0,1) if header in (LAYOUT_COLUMNS,SELECTION_COLUMNS,DEPTH_COLUMNS) else None
        used_mask=number(r[30],0,15) if header in (LAYOUT_COLUMNS,SELECTION_COLUMNS,DEPTH_COLUMNS) else None
        if layout_kind==1:
            if slot!=0 or offset!=480 or storage!=3 or first*16+928>size or count*16<928 or [(extra.get(k,{}).get("offset"),extra.get(k,{}).get("storage")) for k in EXTRA_NAMES]!=[(352,3),(704,3),(768,3)]:raise ValueError("invalid FC4 viewport layout")
        elif layout_kind==0:
            if not used_mask&1 or any(bool(used_mask&(1<<(i+1)))!=(k in extra) for i,k in enumerate(EXTRA_NAMES)):raise ValueError("invalid legacy USED mask")
        if matrix is not None and selection!=2:
            for orientation,m in (("row_vector",matrix),("column_vector",transpose(matrix))):
                result=candidate(m,vp)
                if result is not None:hypotheses.append({"orientation":orientation,**result})
        residual=inverse_residual(matrix,decoded["inverse_projection"]) if matrix is not None and "inverse_projection" in decoded else None
        for h in hypotheses:
            if residual is not None and residual<=1e-4 and 'view_rotation_projection' in decoded:
                h['rotation_lead']=rotation_lead(decoded['inverse_projection'],decoded['view_rotation_projection'],h['orientation'])
        matrices.append(decoded)
        rows.append({"sha256":sha,"command_ordinal":ordinal,"interval":interval,
                     "slot":slot,"offset":offset,"storage":storage,"buffer_bytes":size,
                     "first_constant":first,"constant_count":count,"state":state,"viewport":vp,
                     "projection_candidates":hypotheses,"optional_matrices":extra,"layout_kind":layout_kind,"rdef_used_mask":used_mask,"projection_declared_used":None if used_mask is None else bool(used_mask&1),"unused_fields_may_be_uninitialized":layout_kind==1,
                     "scene_consumer_ordinal":consumer or None,"viewport_count":vp_count,"viewport_index":vp_index,"viewport_index_verified":False,"viewport_selection":selection,"depth_descriptor":depth,"depth_consumer_ordinal":depth_consumer or None,"depth_identity_reported":bool(depth_consumer),
                     "inverse_identity_max_error":residual,"inverse_consistent_candidate":residual is not None and residual<=1e-4,
                     "nearby_temporal_observations":[i for i,f in enumerate(analysis["frames"])
                         if f.get("presentation_interval")==interval and f.get("command_ordinal") is not None
                         and ordinal<=f["command_ordinal"]],"main_camera_verified":False})
    leads=[]
    for j,b in enumerate(rows):
        for i,a in enumerate(rows[:j]):
            if a["interval"]==b["interval"] or a.get("viewport_selection",0)!=0 or b.get("viewport_selection",0)!=0 or any(a[k]!=b[k] for k in ("sha256","slot","offset","storage","viewport")):continue
            for x in a["projection_candidates"]:
                for y in b["projection_candidates"]:
                    if x["orientation"]!=y["orientation"] or x["view_z_sign_candidate"]!=y["view_z_sign_candidate"] or not x["viewport_aspect_matches"] or not y["viewport_aspect_matches"]:continue
                    if not all(math.isclose(u,v,rel_tol=1e-5,abs_tol=1e-8) for u,v in zip(x["projection_coefficients"],y["projection_coefficients"])):continue
                    delta=[v-u for u,v in zip(x["center_offset_pixels_candidate"],y["center_offset_pixels_candidate"])]
                    if 1e-4<max(map(abs,delta))<=1.0001:
                        leads.append({"first":i,"second":j,"orientation":x["orientation"],"relative_offset_pixels":delta,
                                      "absolute_jitter_verified":False})
    continuity=[]
    for j,b in enumerate(rows):
        for i,a in enumerate(rows[:j]):
            if b["interval"]!=a["interval"]+1 or any(a[k]!=b[k] for k in ("sha256","slot","offset","storage","viewport")):continue
            x=matrices[i].get("view_rotation_projection");y=matrices[j].get("previous_view_rotation_projection")
            if x is None or y is None or not all(math.isfinite(v) for m in (x,y) for row in m for v in row):continue
            error=max(abs(u-v) for ar,br in zip(x,y) for u,v in zip(ar,br))
            continuity.append({"first":i,"second":j,"max_element_error":error,"consistent_candidate":error<=1e-5,
                               "engine_frame_identity_verified":False})
    identity_links=[]
    for i,c in enumerate(rows):
        if c["scene_consumer_ordinal"] is None:continue
        matches=[j for j in c["nearby_temporal_observations"]
                 if analysis["frames"][j].get("command_ordinal")==c["scene_consumer_ordinal"]]
        if len(matches)!=1:raise ValueError("camera consumer not present in temporal observations")
        j=matches[0];f=analysis["frames"][j]
        if c["viewport"][:4]!=[0,0,*f.get("scene",[])] or not (f.get("draw") or {}).get("nonempty_submission"):
            raise ValueError("inconsistent camera scene identity link")
        identity_links.append({"camera_index":i,"observation_index":j,"resource_identity_reported":True,
                               "last_writer_verified":False,"same_camera_verified":False})
    return {"samples":rows,"relative_jitter_leads":leads,"view_rotation_continuity_leads":continuity,
            "scene_identity_links":identity_links,
            "depth_identity_links":[{"camera_index":i,"consumer_ordinal":c["depth_consumer_ordinal"],"depth_descriptor":c["depth_descriptor"],"last_writer_verified":False,"same_camera_verified":False} for i,c in enumerate(rows) if c["depth_consumer_ordinal"] is not None],
            "scene_geometry_links":geometry_links(rows,analysis["frames"]),"main_camera_verified":False,
            "same_frame_provenance_verified":False,"activation_allowed":False}
