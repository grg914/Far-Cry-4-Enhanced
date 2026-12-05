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
FULL_COLUMNS=DEPTH_COLUMNS+('full_layout','full_used_mask','full_words_hex')
PARTIAL_COLUMNS=FULL_COLUMNS+('full_present_mask',)
FULL_FIELDS=[["_InvViewMatrix",416,16],["_ViewMatrix",560,16],["_ViewProjectionMatrix",640,16],["_CameraDirection_FOVDeg",48,4],["_CameraDistances",64,4],["_CameraNearPlaneSize",80,4],["_CameraPositionFractions_ZOffsetWS",96,4],["_CameraPositionFractions_ZOffsetWS_Previous",112,4],["_CameraPosition_DistanceScale",128,4],["_CameraPosition_DistanceScale_Previous",144,4],["_DepthScale",224,4],["_ViewportSize",832,4],["_MotionVectorOffsets",848,2]]
def product(a,b):
    return [[sum(a[i][k]*b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]
def full_camera_leads(full,projection,orientation):
    # Only compare matrices; names/USED flags alone do not prove position,
    # coordinate handedness, world-origin rebasing or jitter.
    if not full or projection is None:return None
    mats=[full.get(k,{}).get("values") for k in ("_InvViewMatrix","_ViewMatrix","_ViewProjectionMatrix")]
    if any(v is None for v in mats):return None
    inv,view,combined=mats
    if orientation=="column_vector":inv,view,combined,projection=map(transpose,(inv,view,combined,projection))
    residual=inverse_residual(view,inv)
    if residual is None or not all(math.isfinite(x) for m in (combined,projection) for row in m for x in row):return None
    predicted=product(view,projection)
    error=max(abs(x-y) for a,b in zip(predicted,combined) for x,y in zip(a,b))
    scale=max(1.,max(abs(x) for row in combined for x in row))
    affine=max(abs(inv[3][3]-1),*(abs(inv[i][3]) for i in range(3)))
    return {"view_inverse_error":residual,"view_projection_relative_error":error/scale,
            "affine_inverse_error":affine,"matrix_chain_consistent":max(residual,error/scale,affine)<=1e-4,
            "inverse_view_position_candidate":inv[3][:3],"position_verified":False,"jitter_verified":False}
def combined_projection_leads(full,projection,viewrot,viewport,orientation,used_mask):
    """Separate matrix-derived projection candidates, not actual raster evidence.

    Extract only the first three rows using the orthonormal view basis,
    avoiding cancellation between large world-space translations. The
    fourth row is checked independently against the declared projection.
    Reject changed FOV/depth coefficients and nonperspective transforms.
    Reflection USED is reported, never interpreted as SV_Position use.
    """
    if not full or projection is None or len(viewport)!=6 or viewport[:2]!=[0,0] or viewport[4:]!=[0,1] or min(viewport[2:4])<64:return []
    field=full.get("_ViewMatrix",{})
    view=field.get("values")
    if view is None:return []
    if orientation=="column_vector":view,projection=transpose(view),transpose(projection)
    if any(not math.isfinite(x) or abs(x)>1e8 for m in (view,projection) for row in m for x in row):return []
    if max(abs(view[i][3]) for i in range(3))>1e-6 or abs(view[3][3]-1)>1e-6:return []
    rot=[row[:3] for row in view[:3]]
    residual=max(abs(sum(rot[k][i]*rot[k][j] for k in range(3))-(i==j)) for i in range(3) for j in range(3))
    a,b,c=rot
    det=a[0]*(b[1]*c[2]-b[2]*c[1])-a[1]*(b[0]*c[2]-b[2]*c[0])+a[2]*(b[0]*c[1]-b[1]*c[0])
    if residual>1e-5 or abs(det-1)>1e-5:return []
    baseline=candidate(projection,viewport)
    if not baseline or not baseline["viewport_aspect_matches"]:return []
    combined=full.get("_ViewProjectionMatrix",{})
    result=[]
    for name,m,used,translated in (
        ("_ViewProjectionMatrix",combined.get("values"),combined.get("declared_used"),True),
        ("_ViewRotProjectionMatrix",viewrot,None if used_mask is None else bool(used_mask&4),False)):
        if m is None:continue
        if orientation=="column_vector":m=transpose(m)
        if any(not math.isfinite(x) or abs(x)>1e8 for row in m for x in row):continue
        q=[[sum(rot[k][i]*m[k][j] for k in range(3)) for j in range(4)] for i in range(3)]
        # Relative tolerance for homogeneous perspective coefficients, absolute
        # tolerance for zero terms. Only row 2 X/Y may differ (center offset).
        if any(not math.isclose(q[i][j],projection[i][j],rel_tol=1e-5,abs_tol=1e-6)
               for i in range(3) for j in range(4) if not (i==2 and j<2)):continue
        # Reconstruct the translation row forward, rather than subtracting
        # large positions and mistaking cancellation noise for jitter.
        expected=[projection[3][j]+(sum(view[3][k]*q[k][j] for k in range(3)) if translated else 0.) for j in range(4)]
        if any(not math.isclose(m[3][j],expected[j],rel_tol=1e-5,abs_tol=1e-5) for j in range(4)):continue
        sign=baseline["view_z_sign_candidate"]
        offset=[sign*q[2][0]*viewport[2]/2,-sign*q[2][1]*viewport[3]/2]
        delta=[x-y for x,y in zip(offset,baseline["center_offset_pixels_candidate"])]
        result.append({"field":name,"declared_used":used,"view_declared_used":field.get("declared_used"),
            "projection_declared_used":None if used_mask is None else bool(used_mask&1),
            "center_offset_pixels_candidate":offset,"relative_to_declared_projection_pixels":delta,
            "within_half_pixel_candidate":max(map(abs,offset))<=.5001,
            "rotation_orthonormal_error":residual,"actual_raster_projection_verified":False,
            "jitter_verified":False})
    return result

def rotation_projection_offset_pair(projection,current,previous,viewport,orientation):
    """Rotation-invariant center shifts; neither matrix is assumed unjittered."""
    if orientation not in ("row_vector","column_vector") or any(m is None for m in (projection,current,previous)):
        return None
    if (len(viewport)!=6 or viewport[:2]!=[0,0] or viewport[4:]!=[0,1] or
        not all(math.isfinite(x) and 64<=x<=16384 for x in viewport[2:4])):
        return None
    if orientation=="column_vector":projection,current,previous=map(transpose,(projection,current,previous))
    ref=candidate(projection,viewport)
    if not ref or not ref["viewport_aspect_matches"]:return None
    sx,sy,A,B=ref["projection_coefficients"];sign=ref["view_z_sign_candidate"]
    def dot(a,b):return sum(x*y for x,y in zip(a,b))
    def extract(m):
        if not all(math.isfinite(x) and abs(x)<=1e8 for row in m for x in row):return None
        if any(not math.isclose(m[3][j],projection[3][j],rel_tol=1e-5,abs_tol=1e-6) for j in range(4)):
            return None
        x,y,z,w=([m[i][j] for i in range(3)] for j in range(4))
        norm=dot(w,w)
        if abs(norm-1)>1e-5:return None
        if any(not math.isclose(z[i],A*w[i],rel_tol=1e-5,abs_tol=1e-6) for i in range(3)):return None
        dx,dy=dot(x,w)/norm,dot(y,w)/norm
        u=[(v-dx*k)/sx for v,k in zip(x,w)]
        v=[(v-dy*k)/sy for v,k in zip(y,w)]
        n=[sign*k for k in w]
        axes=[u,v,n]
        residual=max(abs(dot(a,b)-(i==j)) for i,a in enumerate(axes) for j,b in enumerate(axes))
        det=dot(u,[v[1]*n[2]-v[2]*n[1],v[2]*n[0]-v[0]*n[2],v[0]*n[1]-v[1]*n[0]])
        if residual>1e-5 or abs(det-1)>1e-5:return None
        return [dx*viewport[2]/2,-dy*viewport[3]/2]
    now,before=extract(current),extract(previous)
    if now is None or before is None:return None
    delta=[a-b for a,b in zip(now,before)]
    return {"current_center_offset_pixels":now,"previous_center_offset_pixels":before,
            "current_minus_previous_pixels":delta,
            "within_one_pixel_relative_candidate":max(map(abs,delta))<=1.0001,
            "previous_unjittered_verified":False,"same_camera_verified":False,
            "actual_raster_projection_verified":False,"jitter_verified":False,"activation_allowed":False}

def reprojection_from_horizontal_fov(sample,extent):
    """Hypothesis derived from FC4's real v0.53 sample, not an engine setter.
    Column-major fields are already decoded to row-vector mathematical form.
    Use a camera-relative origin to avoid large world-coordinate cancellation."""
    w,h=extent
    if not (64<=w<=16384 and 64<=h<=16384):return None
    if sample.get("layout_kind")!=1 or sample.get("state")!=3 or sample.get("depth_descriptor")!=[w,h,19,1]:return None
    full=sample.get("full_camera_fields",{})
    def field(name):return full.get(name,{}).get("values")
    p=sample.get("projection_matrix_candidate");prev_vp=sample.get("previous_viewrot_matrix_candidate")
    view=field("_ViewMatrix");iv=field("_InvViewMatrix");pos=field("_CameraPosition_DistanceScale");prevpos=field("_CameraPosition_DistanceScale_Previous");direction=field("_CameraDirection_FOVDeg");dist=field("_CameraDistances");vp=field("_ViewportSize")
    if any(x is None for x in (p,prev_vp,view,iv,pos,prevpos,direction,dist,vp)):return None
    vectors=[*pos[:3],*prevpos[:3],*direction,*dist[:2],*vp]
    if any(x is None or not math.isfinite(x) or abs(x)>1e8 for x in vectors):return None
    if not 1<direction[3]<179 or vp[:2]!=[w,h]:return None
    if max(abs(pos[i]-iv[3][i]) for i in range(3))>1e-3:return None
    if max(abs(direction[i]+view[i][2]) for i in range(3))>1e-4:return None
    proj=candidate(p,[0,0,w,h,0,1])
    if not proj or not proj["reversed_z_candidate"] or proj["view_z_sign_candidate"]!=-1 or not proj["viewport_aspect_matches"] or max(map(abs,proj["center_offset_pixels_candidate"]))>1e-4:return None
    if not all(math.isclose(x,y,rel_tol=1e-5) for x,y in zip(dist[:2],[proj["near_candidate"],proj["far_candidate"]])):return None
    # Finite, centered projection with w=-z: analytical inverse.
    def inverse_projection(m):
        sx,sy,A,B=m[0][0],m[1][1],m[2][2],m[3][2]
        return [[1/sx,0,0,0],[0,1/sy,0,0],[0,0,0,1/B],[0,0,-1,A/B]]
    old=product(prev_vp,inverse_projection(p))
    current=[row[:] for row in view];current[3]=[0.,0.,0.,1.]
    def rigid(m):
        return max([abs(sum(m[i][k]*m[j][k] for k in range(3))-(i==j)) for i in range(3) for j in range(3)]+[abs(m[i][3]) for i in range(3)]+[abs(m[3][3]-1)]+[abs(m[3][i]) for i in range(3)])<=1e-4
    if not rigid(current) or not rigid(old):return None
    old[3]=[sum((pos[k]-prevpos[k])*old[k][j] for k in range(3)) for j in range(3)]+[1.]
    q=[row[:] for row in p];q[0][0]=1/math.tan(math.radians(direction[3])/2);q[1][1]=q[0][0]*w/h
    matrix=product(product(product(inverse_projection(q),transpose(current)),old),q)
    return {"matrix":matrix,"horizontal_fov_deg_candidate":direction[3],"vertical_fov_deg_candidate":math.degrees(2*math.atan(1/q[1][1])),"camera_relative_translation":old[3][:3],"actual_raster_projection_verified":False}
def fp16_candidates(value):
    """CPU quantization hypotheses, not a GPU rounding-mode attestation."""
    if not math.isfinite(value) or abs(value)>65504:return None
    raw=struct.pack("<e",value)
    nearest=struct.unpack("<e",raw)[0]
    bits=struct.unpack("<H",raw)[0]
    toward_zero=nearest
    if abs(nearest)>abs(value):
        toward_zero=struct.unpack("<e",struct.pack("<H",bits-1))[0]
    return nearest,toward_zero

def compare_native_pair(camera,motion,surface):
    """Compare sampled values with the static conditional motion equation.
    Independent color is excluded. Camera identity links are supplementary:
    the matrix-to-pixel numeric test needs an exact matrix ordinal, but no
    separate geometry-camera sample. No branch or GPU execution attestation.
    """
    if not motion or not surface or surface.get("native_split") is not True:return None
    if motion.get("state")!=3 or surface.get("state")!=3:return None
    ordinal=motion.get("command_ordinal")
    if not ordinal or ordinal!=surface["ordinals"][1]:return None
    raw=motion.get("matrix_words")
    if raw is None or len(raw)!=16 or any(v is None or not math.isfinite(v) for v in raw):return None
    w,h=surface["extent"]
    linked=[r for r in (camera or {}).get("samples",[]) if r.get("depth_consumer_ordinal")==ordinal and
            r.get("state")==3 and r.get("layout_kind")==1 and r.get("viewport")==[0,0,w,h,0,1]
            and r.get("depth_descriptor")==[w,h,19,1]]
    points=[]
    incoming={(r["x"],r["y"]):r["motion"] for r in surface.get("incoming_motion_samples") or []}
    branch_points=[]
    quantization={"components":0,"nearest_matches":0,"toward_zero_matches":0}
    def valid_vector(v):
        return v is not None and len(v)==2 and all(x is not None and math.isfinite(x) for x in v)
    for row in surface.get("pair_samples") or []:
        d=row["depth"];mv=row["motion"]
        if not valid_vector(mv):continue
        x,y=row["x"],row["y"]
        src=incoming.get((x,y))
        valid_src=valid_vector(src)
        object_branch=valid_src and (src[0]!=0 or src[1]!=0)
        # The exact static conditional keeps a nonzero input vector. This
        # comparison is independent of depth validity and homogeneous W.
        if object_branch:
            branch_points.append({"x":x,"y":y,"candidate_branch":"object_passthrough",
                "predicted_uv":src,"error_render_pixels":[(src[0]-mv[0])*w,(src[1]-mv[1])*h]})
        if d is None or not math.isfinite(d) or not 0<=d<=1:continue
        clip=[2*(x+.5)/w-1,1-2*(y+.5)/h,d,1]
        prev=[sum(raw[4*i+k]*clip[k] for k in range(4)) for i in range(4)]
        if not all(math.isfinite(v) for v in prev) or abs(prev[3])<1e-8:continue
        uv=[.5*(prev[0]/prev[3]-clip[0]),.5*(clip[1]-prev[1]/prev[3])]
        err=[(uv[0]-mv[0])*w,(uv[1]-mv[1])*h]
        # Preserve legacy unconditional fallback residuals for comparison
        # with CI291; never interpret them as object-branch errors.
        points.append({"x":x,"y":y,"predicted_uv":uv,"error_render_pixels":err,
                       "incoming_branch":"object_passthrough" if object_branch else ("camera" if valid_src else "unknown")})
        if valid_src and not object_branch:
            branch_points.append({"x":x,"y":y,"candidate_branch":"camera",
                                  "predicted_uv":uv,"error_render_pixels":err})
            # Compare only camera-branch components representable as finite
            # binary16, and only when the observed value itself is binary16.
            for expected,observed in zip(uv,mv):
                q=fp16_candidates(expected);o=fp16_candidates(observed)
                if q is None or o is None or o[0]!=observed:continue
                quantization["components"]+=1
                quantization["nearest_matches"]+=int(q[0]==observed)
                quantization["toward_zero_matches"]+=int(q[1]==observed)
    if not points and not branch_points:return None
    identity=max(abs(raw[4*i+j]-float(i==j)) for i in range(4) for j in range(4))
    def peak(rows,key):
        if key=="predicted_uv":
            return max((abs(v)*size for p in rows for v,size in zip(p[key],(w,h))),default=None)
        return max((abs(v) for p in rows for v in p[key]),default=None)
    predicted=peak(points,"predicted_uv")
    summary={}
    for name in ("camera","object_passthrough"):
        rows=[p for p in branch_points if p["candidate_branch"]==name]
        magnitude=peak(rows,"predicted_uv")
        summary[name]={"sample_count":len(rows),"max_abs_error_render_pixels":peak(rows,"error_render_pixels"),
                       "max_predicted_component_render_pixels":magnitude,
                       "nontrivial_motion_candidate":magnitude is not None and magnitude>=.25}
    return {"scope":"native_split_camera_fallback_numerical_agreement",
            "linked_camera_ordinals":[r["command_ordinal"] for r in linked],
            "matrix_identity_max_error":identity,"samples":points,"sample_count":len(points),
            "max_abs_error_render_pixels":peak(points,"error_render_pixels"),
            "max_predicted_component_render_pixels":predicted,
            "nontrivial_motion_candidate":predicted is not None and predicted>=.25,
            "incoming_branch_comparison":branch_points,"incoming_branch_summary":summary,
            "camera_fp16_quantization_candidates":{**quantization,"actual_rounding_verified":False},
            "fallback_residual_includes_hypothetical_object_pixels":any(p["incoming_branch"]=="object_passthrough" for p in points),
            "fallback_branch_verified":False,"dense_motion_verified":False,
            "same_frame_verified":False,"jitter_verified":False,"activation_allowed":False}

def compare_reprojection_samples(camera,motion,surface):
    if surface and surface.get("native_split") is True:
        return compare_native_pair(camera,motion,surface)
    if not camera or not motion or not surface or motion.get("state")!=3 or surface.get("state")!=3:return None
    if motion["command_ordinal"]!=surface["ordinals"][1]:return None
    # The raw constant buffer stores the four dot-product vectors. Transpose
    # them into the row-vector transform used by the CPU audit.
    raw=motion["matrix_words"]
    if raw is None or len(raw)!=16 or any(v is None for v in raw):return None
    observed=transpose([raw[i:i+4] for i in range(0,16,4)])
    w,h=surface["extent"];leads=[]
    for row in camera["samples"]:
        if row.get("depth_consumer_ordinal")!=motion["command_ordinal"]:continue
        hypothesis=reprojection_from_horizontal_fov(row,[w,h])
        if hypothesis is None:continue
        error=max(abs(x-y) for a,b in zip(hypothesis["matrix"],observed) for x,y in zip(a,b))
        leads.append({"sha256":row["sha256"],"max_matrix_error":error,**hypothesis})
    if not leads:return None
    points=[]
    for row in surface["samples"]:
        if row["depth"] is None or not 0<=row["depth"]<=1 or any(v is None for v in row["motion"]):continue
        clip=[2*(row["x"]+.5)/w-1,1-2*(row["y"]+.5)/h,row["depth"],1]
        prev=[sum(clip[k]*observed[k][j] for k in range(4)) for j in range(4)]
        if not all(math.isfinite(v) for v in prev) or abs(prev[3])<1e-8:continue
        uv=[(prev[0]/prev[3]-clip[0])*.5,(clip[1]-prev[1]/prev[3])*.5]
        err=[(uv[0]-row["motion"][0])*w,(uv[1]-row["motion"][1])*h]
        points.append({"x":row["x"],"y":row["y"],"predicted_uv":uv,"error_render_pixels":err})
    return {"camera_candidates":leads,"samples":points,"sample_count":len(points),"max_abs_error_render_pixels":max((abs(v) for p in points for v in p["error_render_pixels"]),default=None),"dense_motion_verified":False,"jitter_verified":False,"activation_allowed":False}

def decode_full(ready,layout,mask,raw,present=None):
    if present is None:present=8191 if layout else 0
    if layout not in (0,1) or not 0<=mask<8192 or not 0<=present<8192 or bool(present)!=bool(layout) or mask&~present or (not layout and raw):raise ValueError("invalid full camera layout")
    if not layout:return {}
    if not ready:
        if raw:raise ValueError("unready full camera bytes")
        return {}
    if not re.fullmatch(r"[0-9a-f]{688}",raw):raise ValueError("invalid full camera words")
    result={};cursor=0
    for i,(name,offset,count) in enumerate(FULL_FIELDS):
        words=raw[cursor:cursor+count*8];cursor+=count*8
        if not present&(1<<i):
            if words!='0'*(count*8):raise ValueError('nonzero absent camera field')
            continue
        if count==16:
            values=decode_matrix(words,3)
            if not all(math.isfinite(x) for row in values for x in row):values=None
        else:
            values=[struct.unpack("<f",struct.pack("<I",int(words[j:j+8],16)))[0] for j in range(0,len(words),8)]
            values=[x if math.isfinite(x) else None for x in values]
        result[name]={"offset":offset,"declared_used":bool(mask&(1<<i)),"values":values}
    return result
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
    if header not in (COLUMNS,EXTENDED_COLUMNS,IDENTITY_COLUMNS,VIEWPORT_COLUMNS,LAYOUT_COLUMNS,SELECTION_COLUMNS,DEPTH_COLUMNS,FULL_COLUMNS,PARTIAL_COLUMNS):raise ValueError("invalid camera header")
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
        selection=number(r[31],0,2) if header in (SELECTION_COLUMNS,DEPTH_COLUMNS,FULL_COLUMNS,PARTIAL_COLUMNS) else 0
        if selection==2:
            if vp!=[0]*6:raise ValueError("invalid absent viewport")
        elif not (64<=vp[2]<=32768 and 64<=vp[3]<=32768 and 0<=vp[4]<=vp[5]<=1 and (selection==1 or vp[4:]==[0,1])):
            raise ValueError("invalid camera viewport")
        key=(interval,sha,tuple(vp)) if header in (IDENTITY_COLUMNS,VIEWPORT_COLUMNS,LAYOUT_COLUMNS,SELECTION_COLUMNS,DEPTH_COLUMNS,FULL_COLUMNS,PARTIAL_COLUMNS) else (interval,sha)
        if key in seen:raise ValueError("duplicate camera observation")
        seen.add(key)
        consumer=number(r[26],0,2**64-1) if header in (IDENTITY_COLUMNS,VIEWPORT_COLUMNS,LAYOUT_COLUMNS,SELECTION_COLUMNS,DEPTH_COLUMNS,FULL_COLUMNS,PARTIAL_COLUMNS) else 0
        vp_count=number(r[27],0 if selection==2 else 1,16) if header in (VIEWPORT_COLUMNS,LAYOUT_COLUMNS,SELECTION_COLUMNS,DEPTH_COLUMNS,FULL_COLUMNS,PARTIAL_COLUMNS) else 1
        vp_index=number(r[28],0,max(0,vp_count-1)) if header in (VIEWPORT_COLUMNS,LAYOUT_COLUMNS,SELECTION_COLUMNS,DEPTH_COLUMNS,FULL_COLUMNS,PARTIAL_COLUMNS) else 0
        if consumer and (vp_count!=1 or selection!=0):raise ValueError("multi-viewport sample cannot claim identity link")
        if consumer and consumer<=ordinal:raise ValueError("invalid camera consumer order")
        if state==3 and not re.fullmatch(r"[0-9a-f]{128}",r[16]) or state!=3 and r[16]:
            raise ValueError("inconsistent camera readback")
        depth=[number(x,0,65536) for x in r[32:36]] if header in (DEPTH_COLUMNS,FULL_COLUMNS,PARTIAL_COLUMNS) else [0]*4
        depth_consumer=number(r[36],0,2**64-1) if header in (DEPTH_COLUMNS,FULL_COLUMNS,PARTIAL_COLUMNS) else 0
        if depth!=[0]*4 and not (64<=depth[0]<=16384 and 64<=depth[1]<=16384 and depth[2]==19 and depth[3] in (1,2,4)):raise ValueError('invalid focused depth descriptor')
        if depth_consumer and (depth==[0]*4 or depth_consumer<=ordinal):raise ValueError('invalid depth identity order')
        hypotheses=[];extra={};decoded={};ranges=[(offset,offset+64)]
        matrix=decode_matrix(r[16],storage) if state==3 else None
        if header in (EXTENDED_COLUMNS,IDENTITY_COLUMNS,VIEWPORT_COLUMNS,LAYOUT_COLUMNS,SELECTION_COLUMNS,DEPTH_COLUMNS,FULL_COLUMNS,PARTIAL_COLUMNS):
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
        layout_kind=number(r[29],0,1) if header in (LAYOUT_COLUMNS,SELECTION_COLUMNS,DEPTH_COLUMNS,FULL_COLUMNS,PARTIAL_COLUMNS) else None
        used_mask=number(r[30],0,15) if header in (LAYOUT_COLUMNS,SELECTION_COLUMNS,DEPTH_COLUMNS,FULL_COLUMNS,PARTIAL_COLUMNS) else None
        if layout_kind==1:
            if slot!=0 or offset!=480 or storage!=3 or first*16+928>size or count*16<928 or [(extra.get(k,{}).get("offset"),extra.get(k,{}).get("storage")) for k in EXTRA_NAMES]!=[(352,3),(704,3),(768,3)]:raise ValueError("invalid FC4 viewport layout")
        elif layout_kind==0:
            if not used_mask&1 or any(bool(used_mask&(1<<(i+1)))!=(k in extra) for i,k in enumerate(EXTRA_NAMES)):raise ValueError("invalid legacy USED mask")
        if matrix is not None and selection!=2:
            for orientation,m in (("row_vector",matrix),("column_vector",transpose(matrix))):
                result=candidate(m,vp)
                if result is not None:hypotheses.append({"orientation":orientation,**result})
        residual=inverse_residual(matrix,decoded["inverse_projection"]) if matrix is not None and "inverse_projection" in decoded else None
        full_layout=number(r[37],0,1) if header in (FULL_COLUMNS,PARTIAL_COLUMNS) else 0
        full_mask=number(r[38],0,8191) if header in (FULL_COLUMNS,PARTIAL_COLUMNS) else 0
        if full_layout and layout_kind!=1:raise ValueError('full fields require FC4 layout')
        present=number(r[40],0,8191) if header==PARTIAL_COLUMNS else (8191 if full_layout else 0)
        full=decode_full(state==3,full_layout,full_mask,r[39] if header in (FULL_COLUMNS,PARTIAL_COLUMNS) else '',present)
        for h in hypotheses:
            if full:
                h['full_camera_lead']=full_camera_leads(full,matrix,h['orientation'])
                if selection==0 and vp_count==1:
                    h['combined_projection_leads']=combined_projection_leads(full,matrix,decoded.get('view_rotation_projection'),vp,h['orientation'],used_mask)
                elif layout_kind==1 and selection==1 and vp_count>1 and depth[:2]==vp[2:4]:
                    # Matrix-only comparison at a depth-matched candidate extent.
                    # Multiple bound viewports leave actual raster routing unknown.
                    # Keep separate from single-viewport evidence and all gates.
                    h['ambiguous_viewport_matrix_leads']=combined_projection_leads(
                        full,matrix,decoded.get('view_rotation_projection'),vp,h['orientation'],used_mask)
            if layout_kind==1 and (selection==0 and vp_count==1 or selection==1 and vp_count>1 and depth[:2]==vp[2:4]):
                relative=rotation_projection_offset_pair(matrix,decoded.get('view_rotation_projection'),
                    decoded.get('previous_view_rotation_projection'),vp,h['orientation'])
                if relative is not None:
                    relative['viewport_routing_verified']=False
                    h['rotation_projection_offset_pair']=relative
            if residual is not None and residual<=1e-4 and 'view_rotation_projection' in decoded:
                h['rotation_lead']=rotation_lead(decoded['inverse_projection'],decoded['view_rotation_projection'],h['orientation'])
        matrices.append(decoded)
        # Preserve finite observed matrices for the same-ordinal reprojection audit.
        finite_matrix=lambda m: m if m is not None and all(math.isfinite(x) for row in m for x in row) else None
        rows.append({"sha256":sha,"command_ordinal":ordinal,"interval":interval,
                     "slot":slot,"offset":offset,"storage":storage,"buffer_bytes":size,
                     "first_constant":first,"constant_count":count,"state":state,"viewport":vp,
                     "projection_candidates":hypotheses,"optional_matrices":extra,"layout_kind":layout_kind,"rdef_used_mask":used_mask,"projection_declared_used":None if used_mask is None else bool(used_mask&1),"unused_fields_may_be_uninitialized":layout_kind==1,
                     "scene_consumer_ordinal":consumer or None,"viewport_count":vp_count,"viewport_index":vp_index,"viewport_index_verified":False,"viewport_selection":selection,"depth_descriptor":depth,"depth_consumer_ordinal":depth_consumer or None,"depth_identity_reported":bool(depth_consumer),
                     "inverse_identity_max_error":residual,"inverse_consistent_candidate":residual is not None and residual<=1e-4,
                     "nearby_temporal_observations":[i for i,f in enumerate(analysis["frames"])
                         if f.get("presentation_interval")==interval and f.get("command_ordinal") is not None
                         and ordinal<=f["command_ordinal"]],"projection_matrix_candidate":finite_matrix(matrix),"previous_viewrot_matrix_candidate":finite_matrix(decoded.get("previous_view_rotation_projection")),"full_camera_fields":full,"full_camera_layout":bool(full_layout),"full_camera_used_mask":full_mask,"full_camera_present_mask":present,"main_camera_verified":False})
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
