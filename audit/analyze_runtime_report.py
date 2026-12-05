"""Inspect a bounded FC4 diagnostic report; no activation decision."""
import argparse
import csv
import io
import json
import math
import re
import struct
from pathlib import Path

DIGEST = re.compile(r"[0-9a-f]{64}")
HEX = re.compile(r"[0-9a-f]{224}")
PADDED_TEMPORAL_DIGEST = "91ae2cd5bba4515b3f24525ae046e20b6361213012783f4c10f3c593880bfb20"

def target(value):
    if not isinstance(value, dict):
        raise ValueError("invalid target")
    fields = tuple(value.get(k) for k in ("width", "height", "samples", "format"))
    if any(type(x) is not int or not 0 <= x <= 0xffffffff for x in fields):
        raise ValueError("invalid descriptor")
    return fields

CANDIDATE_LABELS=frozenset({"motion_candidate","temporal_scene","depth_candidate","smaa_candidate"})

def candidate_roles_from_audit(audit):
    roles={}
    for item in audit["candidates"]:
        if item["stage"]!="pixel":
            continue
        selected=CANDIDATE_LABELS.intersection(item["labels"])
        if selected:
            roles.setdefault(item["sha256"],set()).update(selected)
    return validate_candidate_roles({sha:sorted(labels) for sha,labels in sorted(roles.items())})

def validate_candidate_roles(roles):
    if not isinstance(roles,dict) or not 1<=len(roles)<=128:
        raise ValueError("invalid candidate role registry")
    for sha,labels in roles.items():
        if not isinstance(sha,str) or not DIGEST.fullmatch(sha) or not isinstance(labels,list) or not labels:
            raise ValueError("invalid candidate role entry")
        if any(not isinstance(x,str) or x not in CANDIDATE_LABELS for x in labels) or labels!=sorted(set(labels)):
            raise ValueError("invalid candidate role labels")
    return roles

def load_candidate_roles(folder):
    packaged=folder/"candidate-roles.json"
    audit=folder/"native-pipeline-evidence.json"
    if packaged.is_file():
        if packaged.stat().st_size>32768:
            raise ValueError("candidate registry too large")
        return validate_candidate_roles(json.loads(packaged.read_text(encoding="utf-8")))
    if audit.is_file():
        if audit.stat().st_size>8*1024*1024:
            raise ValueError("static audit too large")
        return candidate_roles_from_audit(json.loads(audit.read_text(encoding="utf-8")))
    return None # previous diagnostic kits are supported

def upstream_descriptors(producer, keys, matched, scene):
    """Producer-time views; identity does not imply encoding or last writer."""
    present=[k in producer for k in keys]
    if not any(present):
        return None
    if not all(present):
        raise ValueError("incomplete upstream descriptors")
    views={k:target(producer[k]) for k in keys}
    if any(not all(v) or v[2]!=1 for v in views.values()):
        raise ValueError("invalid upstream descriptor")
    # View formats can differ for the same typeless resource, but extents
    # and sample count must agree for the whole-resource identity link.
    if views["output"][:3]!=matched[:3]:
        raise ValueError("producer output geometry conflicts with matched input")
    depth=views["depth_input"]
    return {"views":{k:list(v) for k,v in views.items()},
            "depth_matches_scene_extent":bool(scene[2]==1 and depth[:2]==scene[:2]),
            "depth_encoding_verified":False,"motion_encoding_verified":False,
            "last_writer_verified":False}

def analyze(report, audited, candidate_roles=None):
    if report.get("schema") != 1 or report.get("diagnostic_only") is not True:
        raise ValueError("unsupported report")
    frames = report.get("frames")
    if not isinstance(frames, list) or len(frames) > 32:
        raise ValueError("invalid frame count")
    summary = []
    last_ordinal=0; last_interval=0; last_command=0; tracked=[]; capture_indices=[]
    for i,frame in enumerate(frames):
        sha = frame.get("sha256", "")
        if not DIGEST.fullmatch(sha) or frame.get("match") not in (1, 2):
            raise ValueError("invalid shader identification")
        inputs = frame.get("inputs")
        if not isinstance(inputs, list) or len(inputs) != 5:
            raise ValueError("invalid input list")
        motion, history, scene, previous, accumulation = map(target, inputs)
        output = target(frame.get("backbuffer"))
        pass_output = target(frame.get("output"))
        target(frame.get("depth_attachment"))
        relevant = (motion, history, scene, previous, output)
        if not all(x[0] and x[1] and x[2] for x in relevant):
            geometry = "missing"
        elif any(x[2] != 1 for x in relevant):
            geometry = "multisampled"
        elif any(x[:2] != scene[:2] for x in (motion, history, previous)):
            geometry = "inconsistent"
        elif scene[:2] == output[:2]:
            geometry = "native_size"
        elif scene[0] < output[0] and scene[1] < output[1] and scene[0]*output[1] == scene[1]*output[0]:
            geometry = "smaller_candidate"
        else:
            geometry = "other"
        # Partial passes may reveal dimensions even without temporal history.
        # This is descriptor evidence only, not a complete frame or usable DLSS input.
        partial = (motion, scene, output)
        if not all(x[0] and x[1] and x[2] for x in partial):
            motion_scene = "missing"
        elif any(x[2] != 1 for x in partial):
            motion_scene = "multisampled"
        elif motion[:2] != scene[:2]:
            motion_scene = "inconsistent"
        elif scene[:2] == output[:2]:
            motion_scene = "native_size"
        elif scene[0] < output[0] and scene[1] < output[1] and scene[0]*output[1] == scene[1]*output[0]:
            motion_scene = "smaller_candidate"
        else:
            motion_scene = "other"
        pass_geometry=frame.get("pass_geometry")
        pass_evidence=None
        if pass_geometry is not None:
            if not isinstance(pass_geometry,dict):
                raise ValueError("invalid pass geometry")
            slot=pass_geometry.get("sampled_depth_slot")
            count=pass_geometry.get("viewport_count")
            rtv_count=pass_geometry.get("render_target_count")
            if type(slot) is not int or not -2<=slot<128 or type(count) is not int or not 0<=count<=16 or type(rtv_count) is not int or not 0<=rtv_count<=8:
                raise ValueError("invalid pass geometry metadata")
            depth=target(pass_geometry.get("sampled_depth"))
            if slot<0 and any(depth):
                raise ValueError("depth descriptor without slot")
            viewport=pass_geometry.get("viewport")
            if viewport is not None and (count!=1 or not isinstance(viewport,list) or len(viewport)!=6 or any(type(v) not in (int,float) or not -1e10<=v<=1e10 for v in viewport)):
                raise ValueError("invalid viewport")
            full=None if viewport is None or not all(pass_output[:2]) else (
                viewport[:4]==[0,0,pass_output[0],pass_output[1]] and viewport[4:]==[0,1])
            if not all(pass_output[:3]): extent="missing"
            elif pass_output[:2]==scene[:2]: extent="scene_size"
            elif pass_output[:2]==output[:2]: extent="display_size"
            else: extent="other"
            pass_evidence={"sampled_depth_slot":slot,"sampled_depth":list(depth),
                           "sampled_depth_matches_scene":bool(slot>=0 and all(depth[:2]) and depth[:2]==scene[:2] and depth[2]==1),
                           "target_extent":extent,"render_target_count":rtv_count,
                           "viewport_count":count,"viewport":viewport,"full_target_viewport":full,
                           "semantics_verified":False}
        draw=frame.get("draw")
        draw_evidence=None
        if draw is not None:
            if not isinstance(draw,dict):
                raise ValueError("invalid draw metadata")
            kind,elems,instances=(draw.get(k) for k in ("kind","elements","instances"))
            if type(kind) is not int or not 1<=kind<=4 or any(type(v) is not int or not 0<=v<=0xffffffff for v in (elems,instances)) or (kind<=2 and instances!=1):
                raise ValueError("invalid draw metadata")
            draw_evidence={"kind":("draw","draw_indexed","draw_instanced","draw_indexed_instanced")[kind-1],
                           "elements":elems,"instances":instances,"nonempty_submission":bool(elems and instances),
                           "gpu_execution_verified":False}
        ordinal=frame.get("draw_ordinal")
        interval=frame.get("presentation_interval")
        if ordinal is not None:
            if type(ordinal) is not int or not last_ordinal<ordinal<=0xffffffffffffffff:
                raise ValueError("invalid draw ordinal")
            last_ordinal=ordinal
        if interval is not None:
            if type(interval) is not int or not max(1,last_interval)<=interval<=0xffffffff or ordinal is None:
                raise ValueError("invalid presentation interval")
            last_interval=interval
        elif last_interval:
            raise ValueError("missing presentation interval after anchor")
        command=frame.get("command_ordinal")
        if command is not None:
            if type(command) is not int or not last_command<command<=0xffffffffffffffff or (ordinal is not None and command<ordinal):
                raise ValueError("invalid command ordinal")
            last_command=command
        producer=frame.get("compute_producer")
        producer_evidence=None
        if producer is not None:
            if not isinstance(producer,dict):
                raise ValueError("invalid compute producer")
            digest=producer.get("sha256")
            order=producer.get("command_ordinal")
            depth_match=producer.get("depth_identity_match")
            if not isinstance(digest,str) or not DIGEST.fullmatch(digest) or type(order) is not int or command is None or not 0<order<command or type(depth_match) is not bool:
                raise ValueError("invalid compute producer evidence")
            producer_evidence={"sha256":digest,"command_ordinal":order,"depth_identity_match":depth_match,
                               "resource_identity_match":True,"write_provenance_verified":False,
                               "upstream_descriptors":upstream_descriptors(producer,("depth_input","output"),motion,scene)}
        prepass=frame.get("pixel_prepass")
        pixel_evidence=None
        if prepass is not None:
            if not isinstance(prepass,dict):raise ValueError("invalid pixel prepass")
            prepass_sha,order,role=(prepass.get(k) for k in ("sha256","command_ordinal","matched_input"))
            if not isinstance(prepass_sha,str) or not DIGEST.fullmatch(prepass_sha) or type(order) is not int or command is None or not 0<order<command or type(role) is not int or role not in (1,2):
                raise ValueError("invalid pixel prepass evidence")
            pixel_evidence={"sha256":prepass_sha,"command_ordinal":order,"matched_input":"motion" if role==1 else "depth",
                            "resource_identity_match":True,"write_provenance_verified":False,
                            "upstream_descriptors":upstream_descriptors(prepass,("depth_input","motion_input","output"),
                                motion if role==1 else target(pass_geometry.get("sampled_depth")) if pass_geometry is not None else (0,0,0,0),scene)}
        submitted=frame.get("constant_capture_submitted")
        if "constant_capture_submitted" in frame:
            if type(submitted) is not bool:
                raise ValueError("invalid constant capture marker")
            tracked.append(i)
            if submitted:
                if capture_indices or frame["match"]!=1 or not (frame.get("constant_bytes")==112 or (frame.get("constant_bytes")==128 and sha==PADDED_TEMPORAL_DIGEST)) or ordinal is None or sha not in audited:
                    raise ValueError("invalid constant capture provenance")
                capture_indices.append(i)
        summary.append({"sha256": sha, "audited_constant_layout": sha in audited,
                        "match": frame["match"], "scene": list(scene[:2]),
                        "backbuffer": list(output[:2]), "geometry": geometry,
                        "motion_scene_geometry": motion_scene,"pass_geometry":pass_evidence,"draw":draw_evidence,
                        "draw_ordinal":ordinal,"presentation_interval":interval,"constant_capture_submitted":submitted,
                        "command_ordinal":command,"compute_producer":producer_evidence,"pixel_prepass":pixel_evidence})
    sample = report.get("constant_sample")
    decoded = None
    state = report.get("constant_state")
    if type(state) is not int or not 0 <= state <= 4 or (state == 3) != (sample is not None):
        raise ValueError("invalid capture state")
    if tracked and (len(tracked)!=len(frames) or (state!=4 and bool(capture_indices)!=(state in (2,3)))):
        raise ValueError("inconsistent constant capture provenance")
    if sample is not None:
        sha = sample.get("sha256", "")
        raw = sample.get("hex", "")
        if sha not in audited or not HEX.fullmatch(raw):
            raise ValueError("unknown layout or malformed sample")
        if not any(f["sha256"] == sha and f["match"] == 1 for f in summary):
            raise ValueError("sample not correlated with an exact match")
        observation_index=sample.get("observation_index")
        if tracked:
            if type(observation_index) is not int or observation_index!=capture_indices[0] or summary[observation_index]["sha256"]!=sha:
                raise ValueError("constant sample observation mismatch")
        elif "observation_index" in sample:
            raise ValueError("untracked constant sample index")
        values = struct.unpack("<28f", bytes.fromhex(raw))
        def safe(v):
            return v if math.isfinite(v) else None
        decoded = {"sha256": sha, "matrix_words": list(map(safe, values[:16])),
                   "matrix_declared_used": False if sha==PADDED_TEMPORAL_DIGEST else None,
                   "jitter_declared_used": False if sha==PADDED_TEMPORAL_DIGEST else None,
                   "matrix_and_jitter_semantics_verified":False,
                   "observation_index":observation_index,
                   "presentation_interval":None if observation_index is None else summary[observation_index]["presentation_interval"],
                   "jitter_words": list(map(safe, values[16:20])),
                   "scene_size_words": list(map(safe, values[20:24])),
                   "temporal_words": list(map(safe, values[24:28]))}
    txaa = report.get("txaa_usage")
    usage = None
    if txaa is not None:
        def uint(value):
            if type(value) is not int or not 0 <= value <= 0xffffffff:
                raise ValueError("invalid TXAA usage counter")
            return value
        if not isinstance(txaa, dict):
            raise ValueError("invalid TXAA usage")
        budget=uint(txaa.get("binding_budget")); episodes=uint(txaa.get("binding_episodes"))
        dropped=uint(txaa.get("registry_dropped")); modes=txaa.get("modes")
        if not budget or episodes>budget or not isinstance(modes,list) or len(modes)!=12:
            raise ValueError("invalid TXAA usage bounds")
        total=0
        for i,m in enumerate(modes):
            if not isinstance(m,dict) or type(m.get("mode")) is not int or m["mode"]!=i:
                raise ValueError("invalid TXAA mode")
            created=uint(m.get("created")); binds=uint(m.get("bindings")); draws=uint(m.get("draw_episodes"))
            if draws>binds or (binds and not created):
                raise ValueError("inconsistent TXAA counters")
            total+=binds
        if total>episodes:
            raise ValueError("inconsistent TXAA episodes")
        usage={"binding_episodes":episodes,"budget_exhausted":episodes==budget,"registry_dropped":dropped,
               "created_modes":[m["mode"] for m in modes if m["created"]],
               "bound_modes":[m["mode"] for m in modes if m["bindings"]],
               "draw_modes":[m["mode"] for m in modes if m["draw_episodes"]],
               "difference_draw_modes":[m["mode"] for m in modes if m["mode"]>=8 and m["draw_episodes"]],
               "activation_allowed":False}
    if candidate_roles is not None:
        validate_candidate_roles(candidate_roles)
    candidates=report.get("candidate_usage")
    candidate_usage=None
    if candidates is not None:
        def counter(v):
            if type(v) is not int or not 0<=v<=0xffffffff:
                raise ValueError("invalid candidate usage counter")
            return v
        if not isinstance(candidates,dict):
            raise ValueError("invalid candidate usage")
        budget=counter(candidates.get("binding_budget")); episodes=counter(candidates.get("binding_episodes"))
        dropped=counter(candidates.get("registry_dropped")); rows=candidates.get("rows")
        if not budget or episodes>budget or not isinstance(rows,list) or len(rows)>128:
            raise ValueError("invalid candidate usage bounds")
        total=0;previous=""
        for row in rows:
            if not isinstance(row,dict):
                raise ValueError("invalid candidate row")
            sha=row.get("sha256")
            if not isinstance(sha,str) or not DIGEST.fullmatch(sha) or sha<=previous:
                raise ValueError("invalid or duplicate candidate digest")
            previous=sha
            created=counter(row.get("created")); binds=counter(row.get("bindings")); draws=counter(row.get("draw_episodes"))
            if not created or draws>binds:
                raise ValueError("inconsistent candidate counters")
            total+=binds
        if total>episodes:
            raise ValueError("inconsistent candidate episodes")
        candidate_usage={"binding_episodes":episodes,"budget_exhausted":episodes==budget,
            "registry_dropped":dropped,"created_hashes":[r["sha256"] for r in rows],
            "bound_hashes":[r["sha256"] for r in rows if r["bindings"]],
            "draw_hashes":[r["sha256"] for r in rows if r["draw_episodes"]],
            "activation_allowed":False}
        if candidate_roles is not None:
            # Static labels are hypotheses, even for a confirmed submission.
            unknown=[r["sha256"] for r in rows if r["sha256"] not in candidate_roles]
            candidate_usage["registry_consistent"]=not unknown
            candidate_usage["unrecognized_hashes"]=unknown
            candidate_usage["submitted_by_static_role"]={
                label:[r["sha256"] for r in rows if r["draw_episodes"] and label in candidate_roles.get(r["sha256"],())]
                for label in sorted(CANDIDATE_LABELS)}
            candidate_usage["submitted_candidates"]=[
                {"sha256":r["sha256"],"static_roles":candidate_roles.get(r["sha256"],[]),
                 "draw_episodes":r["draw_episodes"],"semantics_verified":False}
                for r in rows if r["draw_episodes"]]
    links=report.get("consumer_links")
    consumer_links=None
    if links is not None:
        if not isinstance(links,list) or len(links)>32:
            raise ValueError("invalid consumer links")
        consumer_links=[];last=0
        for link in links:
            if not isinstance(link,dict):raise ValueError("invalid consumer link")
            producer,consumer,slot=(link.get(k) for k in ("producer_ordinal","consumer_ordinal","input_slot"))
            sha=link.get("sha256")
            if type(producer) is not int or type(consumer) is not int or not 0<producer<consumer<=0xffffffffffffffff or consumer<=last or type(slot) is not int or not 0<=slot<16 or not isinstance(sha,str) or not DIGEST.fullmatch(sha):
                raise ValueError("invalid consumer link metadata")
            source=target(link.get("source"));dest=target(link.get("target"))
            matches=[i for i,f in enumerate(summary) if f["command_ordinal"]==producer]
            if len(matches)!=1 or not all(source[:2]) or not all(dest[:2]) or source[2]!=1 or dest[2]!=1:
                raise ValueError("invalid consumer link geometry")
            i=matches[0]
            if not summary[i]["draw"] or not summary[i]["draw"]["nonempty_submission"] or target(frames[i]["output"])[:3]!=source[:3]:
                raise ValueError("consumer source does not match observation")
            last=consumer
            consumer_links.append({"observation_index":i,"producer_ordinal":producer,"consumer_ordinal":consumer,
                "sha256":sha,"input_slot":slot,"source":list(source),"target":list(dest),
                "full_display_candidate":dest[:2]==tuple(summary[i]["backbuffer"]) and source[0]<dest[0] and source[1]<dest[1],
                "same_resource_reported":True,"last_writer_verified":False,"hud_boundary_verified":False})
    # Keep candidate signals correlated within one observation. Separate
    # positive findings from missing data; never combine unrelated samples.
    def complete_descriptor_candidate(f):
        g=f["pass_geometry"]
        d=f["draw"]
        return (f["match"]==1 and f["audited_constant_layout"] and
                f["geometry"]=="smaller_candidate" and g is not None and
                g["sampled_depth_matches_scene"] and g["target_extent"]=="display_size" and
                g["render_target_count"]==1 and g["full_target_viewport"] is True and
                d is not None and d["nonempty_submission"])
    evidence={
        "exact_observations":sum(f["match"]==1 for f in summary),
        "multisampled_motion_scene_observation_indices":[i for i,f in enumerate(summary) if f["motion_scene_geometry"]=="multisampled"],
        "partial_motion_scene_candidates":sum(f["motion_scene_geometry"]=="smaller_candidate" for f in summary),
        "depth_size_candidates":sum(f["pass_geometry"] is not None and f["pass_geometry"]["sampled_depth_matches_scene"] for f in summary),
        "descriptor_candidate_indices":[i for i,f in enumerate(summary) if complete_descriptor_candidate(f)],
        "audited_constant_sample_present":decoded is not None,
        "txaa_usage_recorded":usage is not None,
        "candidate_usage_recorded":candidate_usage is not None,
        "compute_identity_candidate_indices":[i for i,f in enumerate(summary) if f["compute_producer"] is not None],
        "pixel_prepass_candidate_indices":[i for i,f in enumerate(summary) if f["pixel_prepass"] is not None],
        "upstream_depth_extent_candidate_indices":[i for i,f in enumerate(summary) if any(
            p is not None and p["upstream_descriptors"] is not None and p["upstream_descriptors"]["depth_matches_scene_extent"]
            for p in (f["compute_producer"],f["pixel_prepass"]))],
        "full_display_consumer_candidates":sum(f["full_display_candidate"] for f in consumer_links or []),
        "blocking_verifications":["actual_scene_color_and_depth_encoding","motion_units_and_sign",
            "camera_and_jitter_conventions","same_frame_resource_provenance",
            "engine_internal_resolution_control","pre_hud_boundary","rtx_reconstruction"],
        "activation_allowed":False}
    return {"observations": len(summary), "frames": summary, "constant_words": decoded,
            "txaa_usage":usage,"candidate_usage":candidate_usage,"consumer_links":consumer_links,"evidence_summary":evidence,"activation_allowed": False}

COMPUTE_COLUMNS=("sha256","bytes","dispatches","depth_slot","uav_slot","depth_w","depth_h",
                 "depth_samples","depth_format","out_w","out_h","out_samples","out_format","groups_x","groups_y","groups_z")

COMPUTE_EXTENDED_COLUMNS=COMPUTE_COLUMNS+('threads_x','threads_y','threads_z','bound_srvs','bound_uavs')

def analyze_compute_inventory(path, analysis):
    """Join the adjacent, bounded compute inventory by digest, never by size alone."""
    if not path.is_file():
        return None
    if path.stat().st_size>2000000:
        raise ValueError("compute inventory too large")
    raw=path.read_bytes()
    if len(raw)>2000000:
        raise ValueError("compute inventory too large")
    reader=csv.reader(io.StringIO(raw.decode("ascii"),newline=""),strict=True)
    header=tuple(next(reader,()))
    if header not in (COMPUTE_COLUMNS,COMPUTE_EXTENDED_COLUMNS):
        raise ValueError("unsupported compute inventory header")
    extended=header==COMPUTE_EXTENDED_COLUMNS
    def number(value, low, high):
        if not re.fullmatch(r"-?[0-9]{1,10}",value):
            raise ValueError("invalid compute integer")
        n=int(value)
        if not low<=n<=high:
            raise ValueError("compute integer outside bounds")
        return n
    def bindings(value,limit):
        result=[];seen=set()
        if not value:return result
        for item in value.split(';'):
            parts=item.split(':')
            if len(parts)!=5:raise ValueError('invalid compute binding')
            slot=number(parts[0],0,limit-1)
            if slot in seen:raise ValueError('duplicate compute binding slot')
            seen.add(slot);result.append({'slot':slot,'descriptor':[number(v,1,0xffffffff) for v in parts[1:]]})
        return result
    by_digest={};first_use_bindings=[]
    row_count=0;dispatches=0;descriptor_candidates=0
    for row in reader:
        row_count+=1
        if row_count>1024 or len(row)!=len(header) or not DIGEST.fullmatch(row[0]):
            raise ValueError("invalid compute inventory row")
        sha=row[0];size=number(row[1],32,16*1024*1024);count=number(row[2],0,100000)
        depth_slot=number(row[3],-2,127);uav_slot=number(row[4],-2,7)
        depth=tuple(number(x,0,0xffffffff) for x in row[5:9])
        output=tuple(number(x,0,0xffffffff) for x in row[9:13])
        groups=tuple(number(x,0,0xffffffff) for x in row[13:16])
        if extended:
            threads=tuple(number(v,0,1024) for v in row[16:19])
            if any(threads) and (not all(threads) or threads[2]>64 or threads[0]*threads[1]*threads[2]>1024):raise ValueError('invalid thread group size')
            srvs=bindings(row[19],16);uavs=bindings(row[20],8)
            if not count and (srvs or uavs):raise ValueError('bindings without dispatch')
            if count:first_use_bindings.append({'sha256':sha,'groups':groups,'threads':threads,'logical_dispatch_extent':[g*t for g,t in zip(groups,threads)] if all(threads) else None,'srvs':srvs,'uavs':uavs,'binding_usage_verified':False})
        if (count and not all(groups)) or (not count and any(groups+depth+output)):
            raise ValueError("inconsistent compute dispatch metadata")
        if (depth_slot<0 and any(depth)) or (uav_slot<0 and any(output)):
            raise ValueError("compute descriptor without slot")
        dispatches+=count
        if dispatches>100000:
            raise ValueError("compute dispatch budget exceeded")
        # Multiple COM shader identities may legitimately share a digest.
        entry=by_digest.setdefault(sha,{"sha256":sha,"bytes":size,"identities":0,"dispatches":0,"first_use_descriptor_candidates":0})
        if entry["bytes"]!=size:
            raise ValueError("inconsistent compute digest size")
        entry["identities"]+=1;entry["dispatches"]+=count
        if (count and depth_slot>=0 and uav_slot>=0 and depth[0] and depth[1]
                and depth[:2]==output[:2] and depth[2]==output[2]==1):
            entry["first_use_descriptor_candidates"]+=1;descriptor_candidates+=1
    linked=[]
    for i,frame in enumerate(analysis["frames"]):
        producer=frame.get("compute_producer")
        if producer is None:continue
        item=by_digest.get(producer["sha256"])
        linked.append({"observation_index":i,"sha256":producer["sha256"],
                       "inventory_has_submitted_digest":bool(item and item["dispatches"]),
                       "inventory_dispatches":item["dispatches"] if item else 0,
                       "same_resource_reported":True,"last_writer_verified":False})
    return {"identity_rows":row_count,"unique_hashes":len(by_digest),"recorded_dispatches":dispatches,
            "first_use_descriptor_candidates":descriptor_candidates,
            "first_use_bindings":first_use_bindings if extended else None,
            "submitted_shaders":sorted((v for v in by_digest.values() if v["dispatches"]),key=lambda v:(-v["dispatches"],v["sha256"])),
            "producer_links":linked,"inventory_completeness_verified":False,"activation_allowed":False}

def final_blit_state(event):
    """Decode optional exact-native-blit binding state; never infer raster UVs."""
    return _publication_raster_state(event,False)

def producer_raster_state(event):
    """Decode optional exact post-FX producer state, not a routing proof."""
    return _publication_raster_state(event,True)

def _publication_raster_state(event,producer):
    key="producer_raster_state" if producer else "final_blit_state"
    if key not in event:return None
    r=event[key]
    fields={"viewport_words","scissors","scissor_enabled","sampler0","topology","geometry_shader_bound"}
    stage_fields={"hull_shader_bound","domain_shader_bound","depth_bound"}
    if producer:
        fields|=stage_fields
        outputs=event.get("outputs",[])
        valid=(event.get("sha256")==FRAME_ROUTE_SHADERS["compose"] and event.get("backbuffer_rtv_mask")==0
               and isinstance(outputs,list) and any(isinstance(v,list) and len(v)==6 and v[0]==0 for v in outputs))
    else:
        valid=(event.get("sha256") in ("1f572a8b21b1d07e4afdcb038aac09162766e1dbce32e43cc519c6254d925b1d","e1be180844d58da6459ac83ba031cbe6284c28eba1a70145b8eff58d9509c5e2")
               and event.get("backbuffer_rtv_mask")==1)
    if not producer and isinstance(r,dict) and set(r)&stage_fields:
        fields|=stage_fields
    if event.get("stage")!="pixel" or not valid or not isinstance(r,dict) or set(r)-{"vertex_sha256","vertex_viewport_index_output","output_policy"}!=fields:
        raise ValueError("invalid "+key+" provenance")
    vertex=r.get("vertex_sha256")
    if vertex is not None and (not isinstance(vertex,str) or not DIGEST.fullmatch(vertex)):
        raise ValueError("invalid final blit vertex digest")
    def uint(x):return type(x) is int and 0<=x<=0xffffffff
    vp=r["viewport_words"];sc=r["scissors"];sampler=r["sampler0"]
    if (not isinstance(vp,list) or len(vp)!=event.get("viewport_count") or len(vp)>16
        or not isinstance(sc,list) or len(sc)>16 or type(r["scissor_enabled"]) is not bool
        or type(r["geometry_shader_bound"]) is not bool or not uint(r["topology"])
        or (sampler is not None and (not isinstance(sampler,list) or len(sampler)!=4
            or not all(uint(x) for x in sampler) or any(not 1<=x<=5 for x in sampler[1:])))):
        raise ValueError("invalid final blit state")
    decoded=[]
    for v in vp:
        if not isinstance(v,list) or len(v)!=6 or not all(uint(x) for x in v):
            raise ValueError("invalid viewport words")
        values=list(struct.unpack("<6f",struct.pack("<6I",*v)))
        if not all(math.isfinite(x) for x in values) or min(values[2:4])<0 or not 0<=values[4]<=values[5]<=1:
            raise ValueError("invalid viewport geometry")
        decoded.append(values)
    for v in sc:
        if not isinstance(v,list) or len(v)!=4 or any(type(x) is not int or not -2**31<=x<2**31 for x in v):
            raise ValueError("invalid scissor rectangle")
    result={"viewports":decoded,"scissors":sc,"scissor_enabled":r["scissor_enabled"],
            "sampler0":sampler,"topology":r["topology"],"geometry_shader_bound":r["geometry_shader_bound"],
            "vertex_sha256":vertex,
            "uv_verified":False,"viewport_selection_verified":False,"raster_coverage_verified":False,"activation_allowed":False}
    for key in stage_fields&fields:
        if type(r[key]) is not bool:raise ValueError("invalid publication raster stage flag")
        result[key]=r[key]
    index_output=r.get("vertex_viewport_index_output")
    if index_output is not None and (type(index_output) is not bool or vertex is None):
        raise ValueError("invalid vertex viewport output signature")
    result["vertex_viewport_index_output"]=index_output
    if "output_policy" in r:
        p=r["output_policy"]
        if (not isinstance(p,list) or len(p)!=9 or not all(uint(v) for v in p) or
                any(p[i]>1 for i in (1,2,8)) or p[3]>3 or p[4]>3 or
                p[5]>15 or p[6]>15 or p[7] not in (2,3) or
                (not p[2] and (p[3] not in (0,3) or p[4] not in (0,3) or p[5]!=p[6]))):
            raise ValueError("invalid publication output policy")
        targets=[v for v in event.get("outputs",[]) if v[0] in (0,1)]
        primary=next((v for v in targets if v[0]==0),None)
        secondary=next((v for v in targets if v[0]==1),None)
        samples=primary[4] if primary else None
        expected_pair=bool(producer and primary and secondary and samples in (1,2)
            and primary[2:5]==secondary[2:5] and primary[5]==87 and secondary[5]==61)
        result["output_policy"]={"sample_mask":p[0],"alpha_to_coverage":bool(p[1]),
            "independent_blend":bool(p[2]),"blend_mask":p[3],"logic_mask":p[4],
            "write_masks":p[5:7],"fill_mode":p[7],"predicated":bool(p[8]),
            "native_mrt_full_write_candidate":bool(expected_pair and
                (p[0]&((1<<samples)-1))==((1<<samples)-1) and
                not (p[1] or p[3] or p[4] or p[8]) and p[5]==15 and p[6]&1 and
                p[7]==3 and not r["scissor_enabled"] and not r.get("depth_bound",True)),
            "actual_coverage_verified":False,"activation_allowed":False}
    # A default-routing lead, not actual coverage or proof of a safe draw.
    result["viewport0_default_candidate"]=bool(decoded and vertex and index_output is False
        and all(result.get(k) is False for k in ("geometry_shader_bound","hull_shader_bound","domain_shader_bound")))
    return result

def publication_draw(event):
    """Optional exact submitted Draw arguments, never execution evidence."""
    if "draw" not in event:return None
    d=event["draw"]
    if (event.get("stage")!="pixel" or not isinstance(d,list) or len(d)!=6
        or any(type(x) is not int for x in d)):
        raise ValueError("invalid publication draw")
    kind,n,instances,start,base,first=d
    if (kind not in (1,2,3,4) or not 0<n<=0xffffffff or not 0<instances<=0xffffffff
        or not 0<=start<=0xffffffff or not -2**31<=base<2**31 or not 0<=first<=0xffffffff
        or (kind in (1,2) and (instances!=1 or first)) or (kind in (1,3) and base)):
        raise ValueError("invalid publication draw arguments")
    return {"kind":kind,"elements":n,"instances":instances,"start":start,"base_vertex":base,"first_instance":first}

def publication_resolve_leads(trace, events):
    """Validate optional resolve submissions against the exact producer RT0."""
    if "resolve_leads" not in trace:return None # older reports: not instrumented
    rows=trace["resolve_leads"]
    if not isinstance(rows,list) or len(rows)>12:raise ValueError("invalid resolve lead count")
    by_order={e["ordinal"]:e for e in events}
    producer="130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5"
    result=[];previous=0;previous_segment=0
    def uint(x):return type(x) is int and 0<x<=0xffffffff
    for r in rows:
        if not isinstance(r,dict) or set(r)!={"segment","source_id","producer_ordinal","ordinal","source","destination","format","destination_backbuffer"}:
            raise ValueError("invalid resolve fields")
        seg,rid,origin,order=(r[k] for k in ("segment","source_id","producer_ordinal","ordinal"))
        if (not uint(seg) or not previous_segment<=seg<=3 or not uint(rid) or rid>128
            or type(origin) is not int or type(order) is not int or not 0<origin<order<=0xffffffffffffffff
            or order<=previous or order in by_order or type(r["destination_backbuffer"]) is not bool
            or type(r["format"]) is not int or r["format"]!=87):
            raise ValueError("invalid resolve identity")
        src,dst=r["source"],r["destination"]
        if (any(not isinstance(v,list) or len(v)!=4 or not all(uint(x) for x in v) for v in (src,dst))
            or src[:2]!=dst[:2] or src[2]<=1 or dst[2]!=1 or src[3]!=87 or dst[3]!=87):
            raise ValueError("invalid resolve geometry")
        event=by_order.get(origin)
        if (event is None or event["segment"]!=seg or event["stage"]!="pixel" or event["sha256"]!=producer
            or [0,rid,*src] not in event["outputs"]):
            raise ValueError("invalid resolve producer provenance")
        # The native recorder chooses the latest matching producer in this segment.
        if any(e["segment"]==seg and origin<e["ordinal"]<order and e["stage"]=="pixel"
               and e["sha256"]==producer and [0,rid,*src] in e["outputs"] for e in events):
            raise ValueError("stale resolve producer")
        if any(e["segment"]>seg and e["ordinal"]<order for e in events):
            raise ValueError("resolve crosses segment boundary")
        result.append({**r,"gpu_completion_verified":False,"last_writer_verified":False,"activation_allowed":False})
        previous=order;previous_segment=seg
    return result

def shader_resolve_candidates(events):
    """Same-segment bindings only, not proof of shader execution or last writer."""
    consumer="d44dfe8af1bf1a227a1a28ed1a22f52b1c06e84e8eb815df2770999ea66c0874"
    producer="130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5"
    alternate="e2e8aff3c6009bf558672b685e332c9043718da1e37cc96bd10dca870d5cc89a"
    prior={};result=[]
    for e in events:
        if e["stage"]!="pixel":continue
        seg=e["segment"];order=e["ordinal"]
        if e["sha256"]==consumer:
            src=next((v for v in e["inputs"] if v[0]==1 and v[4]>1 and v[5]==87),None)
            if src is not None:
                candidates=prior.get((seg,src[1]),[])
                # Latest observed output binding only; intervening unknown
                # commands or native writes may have changed the resource.
                origin=candidates[-1] if candidates else None
                if origin and origin[1][2:]!=src[2:]:origin=None
                if origin and (origin[0]["sha256"] not in (producer,alternate) or origin[1][0]!=0):origin=None
                result.append({"segment":seg,"consumer_ordinal":order,"source":src,
                    "producer_ordinal":origin[0]["ordinal"] if origin else None,
                    "producer_sha256":origin[0]["sha256"] if origin else None,
                    "destination_backbuffer_mask":e.get("backbuffer_rtv_mask",0),
                    "outputs":e["outputs"],"actual_access_verified":False,
                    "last_writer_verified":False,"activation_allowed":False})
        for v in e["outputs"]:prior.setdefault((seg,v[1]),[]).append((e,v))
    return result

def pre_tonemap_resolve_leads(events):
    """Exact observed FP16 2x->1x resolve supplying the known post-FX PS t0.
    Latest *observed* writer only; no inference about omitted commands,
    original allocation roles, linear color or temporal input suitability.
    """
    resolve="e1be180844d58da6459ac83ba031cbe6284c28eba1a70145b8eff58d9509c5e2"
    compose="130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5"
    segment=0;writers={};leads=[]
    for e in events:
        if e["segment"]!=segment:
            segment=e["segment"];writers={}
        if e["stage"]=="pixel" and e["sha256"]==compose:
            scene=next((v for v in e["inputs"] if v[0]==0 and v[4:]==[1,10]),None)
            if scene and scene[1] in writers:
                prior,dst=writers[scene[1]]
                if (prior["stage"]=="pixel" and prior["sha256"]==resolve
                    and not prior.get("backbuffer_rtv_mask",0)
                    and dst[0]==0 and dst[1:]==scene[1:]
                    and len(prior["outputs"])==1):
                    src=next((v for v in prior["inputs"] if v[0]==0),None)
                    if src and src[1]!=dst[1] and src[2:4]==dst[2:4] and src[4:]==[2,10]:
                        leads.append({"segment":segment,"resolve_ordinal":prior["ordinal"],
                                      "producer_ordinal":e["ordinal"],"source":src,"destination":dst,
                                      "actual_access_verified":False,"last_writer_verified":False,
                                      "primary_scene_samples_verified":False,"color_encoding_verified":False,
                                      "activation_allowed":False})
        for v in e["outputs"]:writers[v[1]]=(e,v)
    return leads

def publication_binding_paths(events):
    """Candidate paths through observed bindings, not proof of actual access.
    Keep only the latest observed output per ID and reset at segment boundaries.
    Any unobserved write or different resource view can invalidate a path.
    """
    producer="130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5"
    segment=0;live={};consumers=[];backbuffer=[]
    for e in events:
        if e["segment"]!=segment:
            segment=e["segment"];live={}
        links=[]
        for v in e["inputs"]:
            prior=live.get(v[1])
            if prior and prior["descriptor"]==v[2:]:
                links.append({"input_slot":v[0],"resource_id":v[1],"path":prior["path"]})
        node={"ordinal":e["ordinal"],"sha256":e["sha256"],"stage":e["stage"]}
        if links:
            consumers.append({"segment":segment,**node,"inputs":links,"outputs":e["outputs"]})
        if e.get("backbuffer_rtv_mask",0):
            backbuffer.append({"segment":segment,**node,"rtv_mask":e["backbuffer_rtv_mask"],
                               "paths":links,"producer_connected":bool(links)})
        # A newly observed output supersedes previous provenance, even
        # when the new writer has no recorded producer-connected input.
        for v in e["outputs"]:
            live.pop(v[1],None)
            if e["stage"]=="pixel" and e["sha256"]==producer and v[0]==0:
                live[v[1]]={"descriptor":v[2:],"path":[{**node,"output_slot":0}]}
            elif links:
                # One representative path, not an exhaustive dependency graph.
                live[v[1]]={"descriptor":v[2:],"path":links[0]["path"]+[{**node,"output_slot":v[0]}]}
    return {"consumers":consumers,"backbuffer":backbuffer,"actual_access_verified":False,
            "last_writer_verified":False,"complete_graph":False,"activation_allowed":False}

def publication_present_links(trace, events, identity, startup_rows):
    """Cross-file consistency only, never a trusted engine ownership decision."""
    result={"status":"not_observed","links":[],"primary_chain_verified":False,
            "pre_first_use_verified":False,"activation_allowed":False}
    marked=[(i,e) for i,e in enumerate(events) if "startup_present_seq" in e]
    if not marked:return result
    previous_seq=0;segments=set();candidates=[]
    for i,e in marked:
        seq=e["startup_present_seq"]
        if type(seq) is not int or not previous_seq<seq<=64 or e["segment"] in segments or not i:
            raise ValueError("invalid publication Present sequence")
        p=events[i-1]
        source=next((v for v in p["outputs"] if v[0]==0),None)
        consumer=next((v for v in e["inputs"] if v[0]==0),None)
        sample_count={"e1be180844d58da6459ac83ba031cbe6284c28eba1a70145b8eff58d9509c5e2":2,FRAME_ROUTE_SHADERS["copy"]:1}.get(e["sha256"])
        if (not sample_count or trace["identity_dropped"] or p["segment"]!=e["segment"] or p["ordinal"]+1!=e["ordinal"]
            or p["stage"]!="pixel" or e["stage"]!="pixel"
            or p["sha256"]!=FRAME_ROUTE_SHADERS["compose"]
            or p.get("backbuffer_rtv_mask",0)!=0 or e.get("backbuffer_rtv_mask")!=1
            or not source or source[4:]!=[sample_count,87] or source!=consumer
            or p.get("draw")!=[1,4,1,0,0,0] or e.get("draw")!=[1,4,1,0,0,0]):
            raise ValueError("invalid publication Present pair")
        candidates.append((p,e,seq,sample_count))
        previous_seq=seq;segments.add(e["segment"])
    if identity is None or startup_rows is None:
        result["status"]="sidecar_or_identity_missing"
        return result
    pid,tid=identity
    if any(type(v) is not int or not 0<v<=0xffffffff for v in identity):
        raise ValueError("invalid publication capture identity")
    by_seq={r["seq"]:r for r in startup_rows}
    # Existing diagnostic selection/follow is only a candidate. A matching
    # Present row must refer to that exact selected chain and render thread.
    for p,e,seq,sample_count in candidates:
        row=by_seq.get(seq)
        selection=next((r for r in reversed(startup_rows) if r["seq"]<seq and
                        r["event"] in ("capture_selected","capture_followed")),None)
        if (not row or not selection or row["event"]!="publication_present"
            or row["flags"]!=0 or not row["chain_id"]
            or (row["pid"],row["tid"])!=(pid,tid)
            or (selection["pid"],selection["tid"],selection["chain_id"])!=(pid,tid,row["chain_id"])):
            raise ValueError("publication Present sidecar mismatch")
        result["links"].append({"segment":e["segment"],"producer_ordinal":p["ordinal"],
            "resolve_ordinal":e["ordinal"],"publication_ordinal":e["ordinal"],
            "source_samples":sample_count,"publication_kind":"msaa_2x_resolve" if sample_count==2 else "single_sample_blit",
            "startup_present_seq":seq,"chain_id":row["chain_id"],
            "caller_module":row["module"],"return_rva":row["return_rva"]})
    result["status"]="consistent_selected_chain_binding"
    result["scope"]="same_report_sidecars_not_authenticated"
    return result

PRECOMPOSE_LEADS={"d1ae1b5e2af45a024b1316508d73e05fb5e60315fa1c43516f2aee071d34ed9c":"native_fp16_writer_candidate",
    "91ae2cd5bba4515b3f24525ae046e20b6361213012783f4c10f3c593880bfb20":"scalar_temporal_history",
    "df5f15eb5c9363d32b3dc1a259f147ad1988d9f9e8de821d670accd1c4a3adc8":"scene_rgb_and_auxiliary_mask",
    "214023b74e078a53ea34d6de737962203ef17fcca3985178c8210db957d3351a":"postfx_mask_blur",
    "127568d4e06916810b5e9825433de072a5143abc34afad2282910948414889e7":"bloom_history_and_log_luminance",
    "ea2a798dbc7da2221bfe7adb11cff4b3361511e4bf4d84ac51a674a8433395e7":"luminance_threshold_mask",
    "e4873d55fb234c937cd19331ed8b5d7b321cb05bfde0ca721db7d1fa8f5e8359":"bloom_combination"}
def precompose_color_leads(events):
    """Observed bindings only. A scalar luminance output is not SDK exposure."""
    rows=[];joins=[];latest={};segment=None
    scene_reads={};shared_scene=[]
    scene_copy="df5f15eb5c9363d32b3dc1a259f147ad1988d9f9e8de821d670accd1c4a3adc8"
    for e in events:
        if e["segment"]!=segment:
            latest={};scene_reads={};segment=e["segment"]
        if e["stage"]=="pixel" and e["sha256"]==scene_copy:
            # The static shader preserves scene RGB, but a bound input is
            # not proof of actual sampling or the input's encoding.
            for v in e["inputs"]:
                if v[4:]==[1,10]:scene_reads.setdefault(v[1],{})[v[0]]=(e,v)
        if e["stage"]=="pixel" and e["sha256"] in PRECOMPOSE_LEADS:
            rows.append({"segment":segment,"ordinal":e["ordinal"],"sha256":e["sha256"],
                         "role":PRECOMPOSE_LEADS[e["sha256"]],"inputs":e["inputs"],"outputs":e["outputs"]})
        if e["stage"]=="pixel" and e["sha256"]=="130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5":
            for v in e["inputs"]:
                if v[0]>3:continue
                if v[0]==0 and v[4:]==[1,10]:
                    for prior,source in scene_reads.get(v[1],{}).values():
                        if source[1:]!=v[1:]:continue
                        shared_scene.append({"segment":segment,"scene_copy_ordinal":prior["ordinal"],
                            "scene_copy_input_slot":source[0],"compose_ordinal":e["ordinal"],
                            "resource_id":v[1],"descriptor":v[2:],"observed_intervening_output":False,
                            "actual_access_verified":False,"last_writer_verified":False})
                hit=latest.get(v[1])
                if hit is None:continue
                prior,out=hit
                if out[1:]!=v[1:] or prior["sha256"] not in PRECOMPOSE_LEADS or prior["stage"]!="pixel":continue
                joins.append({"segment":segment,"producer_ordinal":prior["ordinal"],"producer_sha256":prior["sha256"],
                              "output_slot":out[0],"compose_ordinal":e["ordinal"],"compose_input_slot":v[0],
                              "descriptor":v[2:],"last_writer_verified":False})
        for out in e["outputs"]:
            latest[out[1]]=(e,out)
            # A recorded write (including an output of the same draw)
            # invalidates earlier read-side correlation, regardless of format.
            scene_reads.pop(out[1],None)
    return {"observations":rows,"compose_input_binding_leads":joins,
            "shared_scene_input_leads":shared_scene,"scene_encoding_verified":False,
            "pre_exposure_verified":False,"sdk_exposure_verified":False,"activation_allowed":False}

def analyze_pass_trace(path,key='pass_trace', *, startup_rows=None):
    """Only same-segment view identity; selected submissions, not actual reads/writes."""
    if not path.is_file():return None
    if path.stat().st_size>2000000:raise ValueError("active inventory too large")
    raw=json.loads(path.read_text(encoding="utf-8"))
    trace=raw.get(key)
    if trace is None:return None
    if not isinstance(trace,dict) or trace.get("schema")!=1:raise ValueError("invalid pass trace")
    events=trace.get("events");dropped=trace.get("identity_dropped")
    if not isinstance(events,list) or len(events)>96 or type(dropped) is not int or not 0<=dropped<=2304:raise ValueError("invalid trace bounds")
    segment=0;ordinal=0;prior={};geometry={};links=[];link_count=0
    layouts=trace.get('layouts',[])
    if not isinstance(layouts,list) or len(layouts)>24:raise ValueError('invalid trace layouts')
    seen_layouts=set()
    for layout in layouts:
        if not isinstance(layout,dict):raise ValueError('invalid trace layout')
        sha=layout.get('sha256');stage=layout.get('stage');bindings=layout.get('bindings')
        if not isinstance(sha,str) or not DIGEST.fullmatch(sha) or sha in seen_layouts or stage not in ('pixel','compute') or type(layout.get('available')) is not bool or type(layout.get('truncated')) is not bool or not isinstance(bindings,list) or len(bindings)>64 or (not layout['available'] and bindings):raise ValueError('invalid trace layout')
        seen_layouts.add(sha)
        for b in bindings:
            if not isinstance(b,dict) or not isinstance(b.get('name'),str) or not 1<=len(b['name'])<=96 or any(not 32<=ord(c)<=126 for c in b['name']) or any(type(b.get(k)) is not int or not 0<=b[k]<=0xffffffff for k in ('type','slot','count','dimension','return_type')):raise ValueError('invalid trace declaration')
    for e in events:
        if not isinstance(e,dict):raise ValueError("invalid trace event")
        seg,order,stage,sha=(e.get(k) for k in ("segment","ordinal","stage","sha256"))
        if type(seg) is not int or not max(1,segment)<=seg<=min(3,segment+1) or type(order) is not int or not ordinal<order<=0xffffffffffffffff or stage not in ("pixel","compute") or not isinstance(sha,str) or not DIGEST.fullmatch(sha):raise ValueError("invalid trace event identity")
        if seg!=segment:prior={};geometry={}
        segment=seg;ordinal=order
        def views(key,limit):
            rows=e.get(key);seen=set()
            if not isinstance(rows,list) or len(rows)>limit:raise ValueError("invalid trace views")
            for v in rows:
                if not isinstance(v,list) or len(v)!=6 or any(type(x) is not int for x in v):raise ValueError("invalid trace view")
                slot,rid,w,h,samples,fmt=v
                if not 0<=slot<limit or slot in seen or not 1<=rid<=128 or any(not 1<=x<=0xffffffff for x in v[2:]):raise ValueError("invalid trace descriptor")
                seen.add(slot)
                if geometry.setdefault(rid,(w,h,samples))!=(w,h,samples):raise ValueError("inconsistent trace resource geometry")
            return rows
        mask=e.get("backbuffer_rtv_mask",0);vp=e.get("viewport_count",0)
        if type(mask) is not int or not 0<=mask<=255 or type(vp) is not int or not 0<=vp<=16 or (stage=="compute" and (mask or vp)):raise ValueError("invalid trace presentation metadata")
        inputs=views("inputs",16);outputs=views("outputs",8)
        final_blit_state(e);producer_raster_state(e);publication_draw(e)
        for v in inputs:
            for prev,slot in prior.get(v[1],[]):
                link_count+=1
                if len(links)>=4096:continue
                links.append({"segment":seg,"resource_id":v[1],"producer_sha256":prev["sha256"],"producer_stage":prev["stage"],"producer_ordinal":prev["ordinal"],"output_slot":slot,"consumer_sha256":sha,"consumer_stage":stage,"consumer_ordinal":order,"input_slot":v[0],"descriptor":v[2:],"actual_access_verified":False,"last_writer_verified":False})
        for v in outputs:prior.setdefault(v[1],[]).append((e,v[0]))
    backbuffer_draws=[{"segment":e["segment"],"ordinal":e["ordinal"],"sha256":e["sha256"],"rtv_mask":e["backbuffer_rtv_mask"],"viewport_count":e.get("viewport_count",0),"inputs":e["inputs"]} for e in events if e.get("backbuffer_rtv_mask",0)]
    for row in backbuffer_draws:
        e=next(e for e in events if e["ordinal"]==row["ordinal"])
        state=final_blit_state(e)
        if state is not None:row["final_blit_state"]=state
        draw=publication_draw(e)
        if draw is not None:row["draw"]=draw
    producer_states=[]
    for e in events:
        state=producer_raster_state(e)
        if state is not None:producer_states.append({"segment":e["segment"],"ordinal":e["ordinal"],"sha256":e["sha256"],"outputs":e["outputs"],"raster":state,"draw":publication_draw(e)})
    tail=trace.get('publication_tail')
    if tail is not None and (not isinstance(tail,dict) or set(tail)!={'inspected','limited_segments'} or type(tail['inspected']) is not int or not 0<=tail['inspected']<=384 or type(tail['limited_segments']) is not int or not 0<=tail['limited_segments']<=3):raise ValueError('invalid publication tail bounds')
    resolves=publication_resolve_leads(trace,events)
    identity=None
    if "capture_pid" in raw or "capture_tid" in raw:
        identity=(raw.get("capture_pid"),raw.get("capture_tid"))
        if any(type(v) is not int or not 0<v<=0xffffffff for v in identity):
            raise ValueError("invalid capture identity")
    if key!="pass_trace" and any("startup_present_seq" in e for e in events):
        raise ValueError("publication Present outside exact trace")
    present_links=publication_present_links(trace,events,identity,startup_rows)
    return {"publication_present_links":present_links,"pre_tonemap_resolve_leads":pre_tonemap_resolve_leads(events),"producer_raster_states":producer_states,"publication_tail":tail,"publication_binding_paths":publication_binding_paths(events),"shader_resolve_candidates":shader_resolve_candidates(events),"resolve_leads":resolves,"direct_backbuffer_resolve_submissions":None if resolves is None else sum(r["destination_backbuffer"] for r in resolves),"backbuffer_draws":backbuffer_draws,"event_count":len(events),"segments":segment,"identity_dropped":dropped,"links":links,"link_count":link_count,"links_truncated":link_count>len(links),"layouts":layouts,"precompose_color_leads":precompose_color_leads(events),"complete_graph":False,"activation_allowed":False}

MOTION_MATRIX_DIGEST="886924cd7ab3bd22689b241ee0fc7b8548ff268a9a720a9bd8255059815579b7"
def analyze_motion_matrix_sample(path):
    if not path.is_file():return None
    if path.stat().st_size>2_000_000:raise ValueError("active inventory too large")
    raw=json.loads(path.read_text(encoding="utf-8"))
    s=raw.get("motion_matrix_sample")
    if s is None:return None
    if not isinstance(s,dict):raise ValueError("invalid motion matrix sample")
    state=s.get("state");ordinal=s.get("command_ordinal");size=s.get("buffer_bytes")
    if type(state) is not int or not 0<=state<=4 or type(ordinal) is not int or not 0<=ordinal<=2**64-1 or type(size) is not int:raise ValueError("invalid motion matrix state")
    if bool(ordinal)!=bool(size) or (size and size not in (112,128)) or (state in (2,3) and not ordinal) or (state in (0,1) and ordinal):raise ValueError("invalid motion matrix provenance")
    result={"state":state,"command_ordinal":ordinal or None,"buffer_bytes":size,"matrix_words":None,"matrix_declared_used":True,"matrix_semantics_verified":False,"activation_allowed":False}
    if state==3:
        h=s.get("matrix_hex")
        if s.get("sha256")!=MOTION_MATRIX_DIGEST or not isinstance(h,str) or not re.fullmatch(r"[0-9a-f]{128}",h):raise ValueError("invalid motion matrix bytes")
        values=struct.unpack("<16f",bytes.fromhex(h))
        result["matrix_words"]=[x if math.isfinite(x) else None for x in values]
    elif "matrix_hex" in s or "sha256" in s:raise ValueError("unready motion matrix bytes")
    return result

def analyze_motion_binding_join(path, sample):
    """Join the already sampled matrix to exact observed draw bindings only.
    No proof of actual reads, temporal semantics, or frame ownership."""
    if sample is None:return None
    result={"status":"not_observed","binding":None,"actual_access_verified":False,
            "matrix_semantics_verified":False,"activation_allowed":False}
    if sample["state"]!=3:return result
    if not path.is_file():return result
    if path.stat().st_size>2_000_000:raise ValueError("active inventory too large")
    raw=json.loads(path.read_text(encoding="utf-8"))
    trace=raw.get("pass_trace")
    if not trace or trace["identity_dropped"]:return result
    # Called after analyze_pass_trace validates the complete trace schema.
    rows=[e for e in trace["events"] if e["ordinal"]==sample["command_ordinal"]]
    if not rows:return result
    if len(rows)!=1 or rows[0]["sha256"]!=MOTION_MATRIX_DIGEST or rows[0]["stage"]!="pixel":
        raise ValueError("motion matrix trace ordinal mismatch")
    e=rows[0]
    def binding(side,slot):
        return next((v for v in e[side] if v[0]==slot),None)
    depth,motion,out=binding("inputs",0),binding("inputs",1),binding("outputs",0)
    if not depth or not motion or not out or len({depth[1],motion[1],out[1]})!=3:
        result["status"]="incomplete_or_aliased_bindings"
        return result
    result["status"]="same_command_binding_candidates"
    result["binding"]={"segment":e["segment"],"ordinal":e["ordinal"],
        "depth":depth,"motion":motion,"output":out,
        "same_extent":depth[2:4]==motion[2:4]==out[2:4],
        "single_sample":depth[4]==motion[4]==out[4]==1}
    return result

FRAME_ROUTE_SHADERS={"depth":"9de8d342dd2c3f07d6c9d8cf8c2437f74b238374334d54bc372c8c0d7335787b","motion":"886924cd7ab3bd22689b241ee0fc7b8548ff268a9a720a9bd8255059815579b7","copy":"1f572a8b21b1d07e4afdcb038aac09162766e1dbce32e43cc519c6254d925b1d","anchor":"e93204fe42471468c0f79dab72bf261e73881077fc5675d873de7d881e53572d","compose":"130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5"}
def analyze_frame_routes(path, exact_summary, late_summary):
    """Strict observed binding route. Independent trace-local IDs never compare
    across traces; bridge only the same command, stage, full SHA and slot descriptors.
    No guarantee of complete write tracking or of temporal encoding."""
    if exact_summary is None or late_summary is None:return None
    if path.stat().st_size>2_000_000:raise ValueError("active inventory too large")
    raw=json.loads(path.read_text(encoding="utf-8"))
    result={"routes":[],"activation_allowed":False,"last_writer_verified":False,"actual_access_verified":False}
    if exact_summary["identity_dropped"] or late_summary["identity_dropped"]:return result
    exact=raw["pass_trace"]["events"];late=raw["late_trace"]["events"]
    def binding(e,side,slot):return next((x for x in e[side] if x[0]==slot),None)
    def match(e,key,stage="pixel"):return e["sha256"]==FRAME_ROUTE_SHADERS[key] and e["stage"]==stage
    def desc(v,extent,fmt):return v is not None and v[2:]==[*extent,1,fmt]
    def same(a,b):return a is not None and b is not None and a[1:]==b[1:]
    def find(rows,ordinal,key,stage="pixel"):
        return next((e for e in rows if e["ordinal"]==ordinal and match(e,key,stage)),None)
    def unchanged(rows,start,end,rid):
        return not any(start<e["ordinal"]<end and any(v[1]==rid for v in e["outputs"]) for e in rows)
    for m in exact:
        if not match(m,"motion"):continue
        rows=[e for e in exact if e["segment"]==m["segment"]]
        d=find(rows,m["ordinal"]-1,"depth","compute");copy=find(rows,m["ordinal"]+1,"copy")
        if d is None or copy is None:continue
        depth=binding(m,"inputs",0);motion=binding(m,"inputs",1);corrected=binding(m,"outputs",0)
        if depth is None:continue
        extent=depth[2:4]
        if not all(64<=v<=16384 for v in extent):continue
        raw_depth=binding(d,"outputs",0)
        if not (desc(depth,extent,21) and desc(raw_depth,extent,41) and desc(motion,extent,34) and desc(corrected,extent,34) and same(depth,binding(d,"inputs",0)) and same(corrected,binding(copy,"inputs",0)) and same(motion,binding(copy,"outputs",0))):continue
        if len({depth[1],raw_depth[1],motion[1],corrected[1]})!=4:continue
        anchors=[e for e in rows if e["ordinal"]>copy["ordinal"] and match(e,"anchor") and same(motion,binding(e,"inputs",1)) and desc(binding(e,"inputs",0),extent,10)]
        if len(anchors)!=1:continue
        anchor=anchors[0]
        if not unchanged(rows,copy["ordinal"],anchor["ordinal"],motion[1]) or not unchanged(rows,d["ordinal"],anchor["ordinal"],raw_depth[1]):continue
        b=find(late,anchor["ordinal"],"anchor")
        if b is None:continue
        # Require the entire visible binding shape to agree at the join.
        if any(sorted((v[0],*v[2:]) for v in anchor[side])!=sorted((v[0],*v[2:]) for v in b[side]) for side in ("inputs","outputs")):continue
        end_rows=[e for e in late if e["segment"]==b["segment"]]
        color=binding(b,"inputs",0)
        compose=[e for e in end_rows if e["ordinal"]>b["ordinal"] and match(e,"compose") and same(color,binding(e,"inputs",0))]
        if len(compose)!=1:continue
        final=compose[0];sdr=binding(final,"outputs",0);blit=find(end_rows,final["ordinal"]+1,"copy")
        if not desc(sdr,extent,87) or sdr[1]==color[1] or blit is None or blit.get("backbuffer_rtv_mask")!=1 or not same(sdr,binding(blit,"inputs",0)):continue
        if not unchanged(end_rows,b["ordinal"],final["ordinal"],color[1]):continue
        result["routes"].append({"exact_segment":m["segment"],"late_segment":b["segment"],"extent":extent,
            "depth_dispatch":d["ordinal"],"motion_prepass":m["ordinal"],"motion_copy":copy["ordinal"],
            "shared_anchor":anchor["ordinal"],"color_composition":final["ordinal"],"backbuffer_blit":blit["ordinal"],
            "raw_depth_descriptor":raw_depth[2:],"motion_descriptor":motion[2:],
            "fp16_color_descriptor":color[2:],"sdr_color_descriptor":sdr[2:],
            "observed_identity_chain":True,"hdr_encoding_verified":False,"hud_boundary_verified":False,
            "activation_allowed":False})
    return result

def analyze_native_split_surface(s,state,w,h,attempts,rejections,orders):
    # Never expose separate captures as the legacy co-sampled triplet.
    if state==0 or "dense" in s or "write_leads" in s:
        raise ValueError("invalid native split mode")
    da,ma,ca,expired,cs,ct,co=(s.get(k) for k in
        ("depth_accepted","motion_accepted","copy_accepted","expired","color_state","color_attempts","color_ordinal"))
    if any(type(v) is not int for v in (da,ma,ca,expired,cs,ct,co)) or not (
        0<=ca<=ma<=da<=attempts and ca<=1 and 0<=expired<=da and
        1<=cs<=4 and 0<=ct<=8 and 0<=co<=2**64-1):
        raise ValueError("invalid native split progress")
    a,b,c,d,e=orders
    if any(orders):
        if state<2 or ca!=1 or not (0<a and b==a+1 and c==b+1 and d==e==0):
            raise ValueError("invalid native pair route")
    elif state in (2,3) or ca:
        raise ValueError("missing native pair route")
    if (cs in (2,3) and not co) or (co and (cs==1 or not ct)):
        raise ValueError("invalid native color ordinal")
    interval_lead=None
    if "pair_interval" in s or "color_interval" in s:
        pi,ci=s.get("pair_interval"),s.get("color_interval")
        if (any(type(v) is not int or not 0<=v<=2**64-1 for v in (pi,ci)) or
            bool(pi)!=bool(c) or bool(ci)!=bool(co) or
            (pi and ci and (a<=co<=c or (pi<ci and co<c) or (pi>ci and co>a)))):
            raise ValueError("invalid native observation intervals")
        interval_lead={"pair_interval":pi or None,"color_interval":ci or None,
                       "same_observed_interval":bool(pi and ci and pi==ci),
                       "actual_frame_verified":False}
    def decode(key,n,fmt,ready):
        if not ready:
            if key in s:raise ValueError("unready native sample")
            return None
        raw=s.get(key)
        if not isinstance(raw,str) or len(raw)!=n or not re.fullmatch(r"[0-9a-f]+",raw):
            raise ValueError("invalid native sample")
        return [v if math.isfinite(v) else None for v in struct.unpack(fmt,bytes.fromhex(raw))]
    depth=decode("depth_hex",72,"<9f",state==3)
    motion=decode("motion_hex",72,"<18e",state==3)
    color=decode("color_hex",144,"<36e",cs==3)
    incoming=decode("incoming_motion_hex",72,"<18e",state==3) if "incoming_motion_hex" in s else None
    geometry=None
    if any(k in s for k in ("geometry_inspections","geometry_match_ordinal","geometry_match_sha256")):
        n,g,sha=(s.get(k) for k in ("geometry_inspections","geometry_match_ordinal","geometry_match_sha256"))
        known={"3b202fdb2805d19301c6dacde9d8be1e772abc0c4a2711c7c383da5b49d7a449","865199386217214a52004939e872254ff78f48168c9a62d8b94a5d7ed12589d8","1cf946ef4596b47ae3a63dabfde219554b01589b2b238cb29bcf79cbe23f7bff","14ffd8b67bac84e9280c90cb909c0f1cf4852f5e4a618796b17b6019fbd7687a","bf2fdec3e3fc5eec50762352efc327bc5013b1a0a98d38915ea238cc26266770","1cfffc42f2038c1578eb5705ea51c44ccdf87b47f3caab0d60efbcad28635f85","597b7def3cac0015e6c52b8cc4df17b00f9f04205114e68b15140fb4513cfb55","6d5cd9953c90fe12c27136c95a275ecd7edce115bc0e378961a841d81f4cb263","baf028b5fa6b33745e10c0280b9ad52641d73b91b1dbb3dc27c871768c72235e"}
        if (state<2 or not a or type(n) is not int or not 0<=n<=4096 or type(g) is not int or
            not 0<=g<a or (g and (not n or not isinstance(sha,str) or sha not in known)) or (not g and sha is not None)):
            raise ValueError("invalid geometry motion binding lead")
        geometry={"inspections":n,"matched_ordinal":g or None,"sha256":sha,"resource_identity_reported":bool(g),
                  "actual_write_verified":False,"last_writer_verified":False}
    sampling=None
    if "geometry_sampling" in s:
        q=s["geometry_sampling"]
        if not geometry or not geometry["matched_ordinal"] or not isinstance(q,dict) or set(q)!={"samplers","textures"}:
            raise ValueError("invalid geometry sampling provenance")
        def slots(rows,width):
            if not isinstance(rows,list) or len(rows)>16:raise ValueError("invalid geometry sampling rows")
            last=-1
            for row in rows:
                if (not isinstance(row,list) or len(row)!=width or
                    any(type(v) is not int or not 0<=v<=0xffffffff for v in row) or not last<row[0]<16):
                    raise ValueError("invalid geometry sampling slot")
                last=row[0]
            return rows
        samplers=[];textures=[]
        for slot,filt,aniso,u,v,waddr,bias,lo,hi in slots(q["samplers"],9):
            vals=struct.unpack("<3f",struct.pack("<3I",bias,lo,hi))
            if (not 0<=aniso<=16 or any(not 1<=x<=5 for x in (u,v,waddr)) or
                not all(math.isfinite(x) for x in vals) or vals[1]>vals[2]):
                raise ValueError("invalid geometry sampler descriptor")
            samplers.append({"slot":slot,"filter":filt,"max_anisotropy":aniso,
                "address_modes":[u,v,waddr],"mip_lod_bias":vals[0],"min_lod":vals[1],"max_lod":vals[2],
                "anisotropic_filter_candidate":(filt&0x7f)==0x55})
        for slot,tw,th,mips,fmt,first,count in slots(q["textures"],7):
            if not (1<=tw<=16384 and 1<=th<=16384 and 1<=mips<=15 and fmt and first<mips and
                    (count==0xffffffff or 1<=count<=mips-first)):
                raise ValueError("invalid geometry texture descriptor")
            textures.append({"slot":slot,"extent":[tw,th],"resource_mips":mips,"format":fmt,
                             "first_mip":first,"view_mips":mips-first if count==0xffffffff else count})
        sampling={"ordinal":geometry["matched_ordinal"],"sha256":geometry["sha256"],
                  "samplers":samplers,"textures":textures,"sampler_texture_association_verified":False,
                  "material_identity_verified":False,"actual_access_verified":False,"activation_allowed":False}
    constants=None
    if any(k in s for k in ("geometry_constant_state","geometry_constant_copies","geometry_constants_hex")):
        cs_g,n_g=s.get("geometry_constant_state"),s.get("geometry_constant_copies")
        if (geometry is None or type(cs_g) is not int or cs_g not in (2,3,4) or
            type(n_g) is not int or not 0<=n_g<=min(8,geometry["inspections"]) or
            (cs_g in (2,3) and (not geometry["matched_ordinal"] or not n_g)) or
            (cs_g==3 and state!=3)):
            raise ValueError("invalid geometry constant provenance")
        v=decode("geometry_constants_hex",48,"<6f",cs_g==3)
        constants={"state":cs_g,"copies":n_g,"ordinal":geometry["matched_ordinal"] if v is not None else None,
                   "viewport_size":v[:4] if v is not None else None,"motion_offsets":v[4:] if v is not None else None,
                   "matches_extent":v is not None and all(x is not None for x in v[:4]) and
                     v[:2]==[w,h] and math.isclose(v[2],1/w,rel_tol=1e-6) and math.isclose(v[3],1/h,rel_tol=1e-6),
                   "jitter_verified":False,"actual_shader_access_verified":False}
    if "geometry_constant_attempts" in s:
        attempts_g=s["geometry_constant_attempts"]
        if (constants is None or type(attempts_g) is not int or
                not constants["copies"]<=attempts_g<=min(32,geometry["inspections"])):
            raise ValueError("invalid geometry constant attempt budget")
        constants["attempts"]=attempts_g
    binding=None
    if "geometry_binding" in s:
        b=s["geometry_binding"]
        keys=("result","buffer_bytes","first_constant","constant_count")
        if constants is None or not isinstance(b,dict) or set(b)!=set(keys):
            raise ValueError("invalid geometry binding descriptor")
        result,size,first,count=(b[k] for k in keys)
        if (any(type(x) is not int or not 0<=x<=2**32-1 for x in (result,size,first,count)) or
            result>6 or bool(result)!=bool(geometry["matched_ordinal"]) or
            (result in (0,2,6) and any((size,first,count))) or
            (result==1 and (not constants["copies"] or not 864<=size<=65536 or size%16 or
             not 54<=count<=4096 or first>size//16-54)) or
            (constants["state"] in (2,3) and result!=1)):
            raise ValueError("invalid geometry binding provenance")
        binding={**b,"actual_access_verified":False}
        constants["binding_descriptor"]=binding
    luminance=None
    if "luminance_windows" in s:
        q=s["luminance_windows"]
        if not isinstance(q,dict) or set(q)-{"state","attempts","ordinal","buffer_bytes","hex"}:
            raise ValueError("invalid luminance windows")
        ls,la,lo,lb=(q.get(k) for k in ("state","attempts","ordinal","buffer_bytes"))
        if (any(type(v) is not int for v in (ls,la,lo,lb)) or ls not in (1,2,3,4) or not 0<=la<=8 or
            not 0<=lo<=2**64-1 or bool(lo)!=bool(lb) or
            (lo and (not la or not 336<=lb<=4096 or lb%16 or not lo<co or cs==1)) or
            (ls in (2,3) and not lo) or (ls==1 and (lo or co)) or (ls==3 and cs!=3)):
            raise ValueError("invalid luminance provenance")
        raw=q.get("hex")
        if ls==3:
            if not isinstance(raw,str) or not re.fullmatch(r"[0-9a-f]{64}",raw):
                raise ValueError("invalid luminance bytes")
            words=[v if math.isfinite(v) else None for v in struct.unpack("<8f",bytes.fromhex(raw))]
        elif "hex" in q:raise ValueError("unready luminance bytes")
        else:words=None
        luminance={"state":ls,"attempts":la,"ordinal":lo or None,"buffer_bytes":lb,
                   "compose_ordinal":co if lo else None,"raw_windows_hex":raw,
                   "float32_window_at_256":words[:4] if words is not None else None,
                   "float32_window_at_320":words[4:] if words is not None else None,
                   "same_observed_interval_reported":bool(lo),
                   "actual_access_verified":False,"scene_encoding_verified":False,
                   "pre_exposure_verified":False,"sdk_exposure_verified":False}
    native_pair=None
    if "native_motion_pair" in s:
        q=s["native_motion_pair"]
        if not isinstance(q,dict) or type(q.get("state")) is not int or q["state"] not in (1,2,3,4):
            raise ValueError("invalid native motion pair state")
        ps=q["state"]
        if ps==3:
            fields=("pixels","input_nonfinite","input_zero","input_nonzero",
                    "nonzero_equal","nonzero_different","nonzero_output_nonfinite",
                    "peak_abs_half_x","peak_abs_half_y")
            if (state!=3 or not c or set(q)!={"state",*fields} or
                    any(type(q[k]) is not int or q[k]<0 for k in fields) or
                    not 0<w*h<=8388608 or q["pixels"]!=w*h or
                    sum(q[k] for k in fields[1:4])!=q["pixels"] or
                    sum(q[k] for k in fields[4:7])!=q["input_nonzero"] or
                    any(q[k]>0x7bff for k in fields[7:]) or
                    bool(q["peak_abs_half_x"] or q["peak_abs_half_y"])!=bool(q["input_nonzero"])):
                raise ValueError("invalid native motion pair counts")
            peak=[struct.unpack("<e",struct.pack("<H",q[k]))[0] for k in fields[7:]]
            native_pair={**q,"peak_abs_render_pixels":[peak[0]*w,peak[1]*h],
                         "nonzero_passthrough_candidate":q["input_nonzero"]>0 and
                             q["nonzero_equal"]==q["input_nonzero"],
                         "actual_object_motion_verified":False,"actual_execution_verified":False}
        else:
            if set(q)!={"state"} or (ps==1 and state!=1) or (ps==2 and state not in (2,3)):
                raise ValueError("inconsistent native motion pair state")
            native_pair={"state":ps}
    coords=[[(2*x+1)*w//6,(2*y+1)*h//6] for y in range(3) for x in range(3)]
    return {"state":state,"extent":[w,h],"ordinals":orders,"attempts":attempts,"rejections":rejections,
            "samples":None,"native_split":True,"sampled_values_only":True,
            "native_motion_pair_statistics":native_pair,
            "depth_accepted":da,"motion_accepted":ma,"copy_accepted":ca,"expired":expired,
            "pair_samples":None if depth is None else [
                {"x":x,"y":y,"depth":depth[i],"motion":motion[2*i:2*i+2]} for i,(x,y) in enumerate(coords)],
            "incoming_motion_samples":None if incoming is None else [
                {"x":x,"y":y,"motion":incoming[2*i:2*i+2]} for i,(x,y) in enumerate(coords)],
            "geometry_motion_binding_lead":geometry,"geometry_pixel_constants":constants,"geometry_sampling_lead":sampling,
            "color_state":cs,"color_attempts":ct,"color_ordinal":co,
            "observation_interval_lead":interval_lead,"luminance_window_lead":luminance,
            "independent_color_samples":None if color is None else [
                {"x":x,"y":y,"color":color[4*i:4*i+4]} for i,(x,y) in enumerate(coords)],
            "same_frame_verified":False,"dense_valid_verified":False,"hdr_encoding_verified":False,
            "activation_allowed":False}

def analyze_surface_probe(path):
    if not path.is_file():return None
    if path.stat().st_size>2_000_000:raise ValueError("active inventory too large")
    s=json.loads(path.read_text(encoding="utf-8")).get("surface_probe")
    if s is None:return None
    if not isinstance(s,dict):raise ValueError("invalid surface probe")
    state,w,h,attempts,rejections=(s.get(k) for k in ("state","width","height","attempts","rejections"))
    if any(type(x) is not int for x in (state,w,h,attempts,rejections)) or not 0<=state<=4 or not 0<=rejections<=attempts<=8:raise ValueError("invalid surface probe state")
    if state==0:
        if w or h or attempts or rejections:raise ValueError("unarmed surface probe")
    elif not (64<=w<=16384 and 64<=h<=16384):raise ValueError("invalid surface extent")
    orders=s.get("ordinals")
    if not isinstance(orders,list) or len(orders)!=5 or any(type(x) is not int or not 0<=x<=2**64-1 for x in orders):raise ValueError("invalid surface ordinals")
    if s.get("native_split") is True:
        return analyze_native_split_surface(s,state,w,h,attempts,rejections,orders)
    if any(orders):
        a,b,c,d,e=orders
        if state<2 or not (0<a and b==a+1 and c==b+1 and c<d<e and e-c<=10000 and e-d<=256):raise ValueError("invalid surface route")
    elif state in (2,3):raise ValueError("missing surface route")
    result={"state":state,"extent":[w,h],"ordinals":orders,"attempts":attempts,"rejections":rejections,"samples":None,
            "sampled_values_only":True,"dense_valid_verified":False,"hdr_encoding_verified":False,"activation_allowed":False}
    writes=s.get("write_leads")
    if writes is not None:
        fields=("draws","dispatches","depth","motion","color","expected_copy")
        if (not isinstance(writes,dict) or set(writes)!={"truncated",*fields} or
            type(writes["truncated"]) is not bool or state<2 or not all(orders) or
            any(type(writes[k]) is not int or not 0<=writes[k]<=10002 for k in fields)):
            raise ValueError("invalid write leads")
        total=writes["draws"]+writes["dispatches"]
        if total>10002 or total>orders[-1]-orders[0] or any(writes[k]>total for k in fields[2:5]) or writes["expected_copy"]>min(1,writes["draws"]):
            raise ValueError("inconsistent write leads")
        result["write_binding_leads"]={**writes,"scope":"selected nonempty direct draws RTV0-7 and dispatches CS UAV0-7",
            "uncovered":["copy/update/clear/resolve","indirect/auto draws and indirect dispatch",
                         "deferred command lists","OM UAVs/DSV/higher CS UAV slots","other contexts"],
            "last_writer_verified":False,"actual_write_verified":False}
    dense=s.get("dense")
    if dense is not None:
        if not isinstance(dense,dict) or type(dense.get("state")) is not int or not 1<=dense["state"]<=4:
            raise ValueError("invalid dense probe state")
        ds=dense["state"]
        fields=("pixels","depth_nonfinite","depth_out_of_range","depth_zero",
                "motion_nonfinite","motion_zero","motion_half_max")
        if ds==3:
            if state!=3 or set(dense)!={"state",*fields} or any(type(dense.get(k)) is not int for k in fields):
                raise ValueError("invalid dense probe counts")
            n=w*h
            if not 0<n<=8388608 or dense["pixels"]!=n or any(not 0<=dense[k]<=n for k in fields[1:]):
                raise ValueError("invalid dense probe coverage")
            if sum(dense[k] for k in fields[1:4])>n or sum(dense[k] for k in fields[4:])>n:
                raise ValueError("inconsistent dense probe counts")
            result["dense_statistics"]={**dense,"depth_all_finite_and_in_range":
                dense["depth_nonfinite"]==0 and dense["depth_out_of_range"]==0,
                "motion_all_finite":dense["motion_nonfinite"]==0,
                "encoding_verified":False,"last_writer_verified":False}
        else:
            if set(dense)!={"state"} or state==0 or (ds==1 and state!=1) or (ds==2 and state not in (2,3)):
                raise ValueError("inconsistent dense probe state")
            result["dense_statistics"]={"state":ds}
    keys=("depth_hex","motion_hex","color_hex")
    if state!=3:
        if any(k in s for k in keys):raise ValueError("unready surface bytes")
        return result
    values=[]
    for key,n,fmt in zip(keys,(72,72,144),("<9f","<18e","<36e")):
        raw=s.get(key)
        if not isinstance(raw,str) or len(raw)!=n or not re.fullmatch(r"[0-9a-f]+",raw):raise ValueError("invalid surface bytes")
        values.append([v if math.isfinite(v) else None for v in struct.unpack(fmt,bytes.fromhex(raw))])
    rows=[]
    for y in range(3):
        for x in range(3):
            i=y*3+x;rows.append({"x":(2*x+1)*w//6,"y":(2*y+1)*h//6,"depth":values[0][i],"motion":values[1][2*i:2*i+2],"color":values[2][4*i:4*i+4]})
    result["samples"]=rows
    result["sampled_depth_in_unit_interval"]=all(v is not None and 0<=v<=1 for v in values[0])
    result["sampled_motion_finite"]=all(v is not None for v in values[1])
    result["sampled_color_finite"]=all(v is not None for v in values[2])
    return result

def analyze_position_dependencies(path,camera):
    if not path.is_file():return None
    if path.stat().st_size>2_000_000:raise ValueError("active inventory too large")
    stats=json.loads(path.read_text(encoding="utf-8")).get("camera_stats")
    if not isinstance(stats,dict) or "position_dependencies" not in stats:return None
    entries=stats["position_dependencies"]
    if not isinstance(entries,list) or len(entries)>8:raise ValueError("invalid position dependency inventory")
    rows=camera["samples"] if camera else []
    if len(entries)!=len(rows):raise ValueError("position dependency/sample mismatch")
    result=[]
    fields={"_InvProjectionMatrix":range(22,26),"_ProjectionMatrix":range(30,34),
            "_ViewMatrix":range(35,39),"_ViewProjectionMatrix":range(40,44),
            "_ViewRotProjectionMatrix":range(44,48),"_ViewRotProjectionMatrix_Previous":range(48,52),
            "_MotionVectorOffsets":range(53,54)}
    for e,row in zip(entries,rows):
        if (not isinstance(e,dict) or set(e) not in ({"sha256","command_ordinal","available","cb0_rows"},{"sha256","command_ordinal","available","cb0_rows","failure"},{"sha256","command_ordinal","available","cb0_rows","failure","reflected_major","reflected_minor","header_class"}) or
            e["sha256"]!=row["sha256"] or type(e["command_ordinal"]) is not int or
            e["command_ordinal"]!=row["command_ordinal"] or type(e["available"]) is not bool or
            not isinstance(e["cb0_rows"],list) or len(e["cb0_rows"])>58 or
            any(type(i) is not int or not 0<=i<58 for i in e["cb0_rows"]) or
            e["cb0_rows"]!=sorted(set(e["cb0_rows"])) or
            (not e["available"] and e["cb0_rows"]) or (e["available"] and row.get("layout_kind")!=1)):
            raise ValueError("invalid position dependency record")
        failure=e.get("failure")
        if "failure" in e and (type(failure) is not int or not 0<=failure<=11 or (failure==0)!=e["available"]):
            raise ValueError("invalid position dependency failure")
        if "header_class" in e and (any(type(e[k]) is not int or not 0<=e[k]<=15 for k in
            ("reflected_major","reflected_minor")) or type(e["header_class"]) is not int or
            not 0<=e["header_class"]<=4):
            raise ValueError("invalid shader version metadata")
        result.append({**e,"matrix_dependency_candidates":{k:sorted(set(v)&set(e["cb0_rows"]))
                      for k,v in fields.items() if set(v)&set(e["cb0_rows"])},
                      "scope":"conservative straight-line VS4.0/VS5.0 register dependency union",
                      "actual_raster_projection_verified":False,"jitter_verified":False})
    return {"samples":result,"activation_allowed":False}

def analyze_camera_uploads(path,camera):
    """Compare observed bytes only; never attest complete write coverage."""
    if not path.is_file():return None
    if path.stat().st_size>2_000_000:raise ValueError("active inventory too large")
    stats=json.loads(path.read_text(encoding="utf-8")).get("camera_stats")
    if not isinstance(stats,dict) or "upload_comparison" not in stats:return None
    raw=stats["upload_comparison"]
    keys={"enabled","maps","copies","published","rejected","samples","write_coverage_verified","activation_allowed"}
    if (not isinstance(raw,dict) or set(raw)!=keys or type(raw["enabled"]) is not bool or
        raw["write_coverage_verified"] is not False or raw["activation_allowed"] is not False or
        any(type(raw[k]) is not int or not 0<=raw[k]<=1000000 for k in ("maps","copies","published","rejected")) or
        not raw["published"]<=raw["copies"]<=raw["maps"] or raw["rejected"]>raw["maps"]):
        raise ValueError("invalid camera upload counters")
    entries=raw["samples"];rows=camera["samples"] if camera else []
    if not isinstance(entries,list) or len(entries)>8 or len(entries)!=len(rows):
        raise ValueError("camera upload/sample mismatch")
    for e,row in zip(entries,rows):
        if (not isinstance(e,dict) or set(e)!={"command_ordinal","state"} or
            type(e["command_ordinal"]) is not int or e["command_ordinal"]!=row["command_ordinal"] or
            type(e["state"]) is not int or not 0<=e["state"]<=3 or
            (e["state"] and (not raw["enabled"] or row.get("layout_kind")!=1 or not raw["published"])) or
            (e["state"]>=2 and row.get("state")!=3)):
            raise ValueError("invalid camera upload record")
    if not raw["enabled"] and any(raw[k] for k in ("maps","copies","published","rejected")):
        raise ValueError("disabled upload comparison has counters")
    return {**raw,"matched":sum(e["state"]==2 for e in entries),
            "different":sum(e["state"]==3 for e in entries),
            "scope":"same_draw_observed_928_byte_comparison_only","fast_path_verified":False}

def summarize_present_intervals(raw):
    """CPU-side successful Present return intervals, not GPU or displayed frames."""
    if raw is None:return None
    if not isinstance(raw,dict) or set(raw)!={"frequency","dropped","discontinuities","ticks"}:
        raise ValueError("invalid present timing fields")
    f,d,b,t=(raw[k] for k in ("frequency","dropped","discontinuities","ticks"))
    if (type(f) is not int or not 0<=f<=2**63-1 or
        any(type(x) is not int or not 0<=x<=0xffffffff for x in (d,b)) or
        not isinstance(t,list) or len(t)>4096 or (t and not f) or (d and len(t)!=4096) or
        any(type(x) is not int or not 0<x<=2**63-1 for x in t)):
        raise ValueError("invalid present timing values")
    result={"sample_count":len(t),"dropped":d,"discontinuities":b,
            "instrumented_capture":True,"displayed_frames_verified":False,
            "gpu_execution_time_verified":False,"benchmark_comparability_verified":False}
    if not t:return result
    ordered=sorted(t);n=len(t)
    def percentile(p):return 1000*ordered[(n*p+99)//100-1]/f
    slow_count=(n+99)//100
    result.update(average_fps=n*f/sum(t),mean_ms=1000*sum(t)/(n*f),
                  p50_ms=percentile(50),p95_ms=percentile(95),p99_ms=percentile(99),
                  max_ms=1000*ordered[-1]/f,
                  one_percent_low_fps=(slow_count*f/sum(ordered[-slow_count:]) if n>=100 else None),
                  one_percent_low_definition="inverse mean interval of slowest ceil(N/100) samples; minimum N=100")
    return result

def analyze_present_intervals(path):
    if not path.is_file():return None
    if path.stat().st_size>2_000_000:raise ValueError("active inventory too large")
    raw=json.loads(path.read_text(encoding="utf-8"))
    return summarize_present_intervals(raw.get("present_intervals"))

def analyze_files(report_path, registry_folder):
    if report_path.stat().st_size>65536:
        raise ValueError("report too large")
    registry=json.loads((registry_folder/"temporal-constants.json").read_text(encoding="utf-8"))
    result=analyze(json.loads(report_path.read_text(encoding="utf-8")),
                   {e["sha256"] for e in registry},load_candidate_roles(registry_folder))
    result["compute_inventory"]=analyze_compute_inventory(report_path.with_name(report_path.name+".compute.csv"),result)
    from analyze_camera_samples import analyze_camera_inventory
    result["camera_inventory"]=analyze_camera_inventory(report_path.with_name(report_path.name+".camera.csv"),result)
    result["position_dependencies"]=analyze_position_dependencies(report_path.with_name(report_path.name+".active.json"),result["camera_inventory"])
    result["camera_upload_comparison"]=analyze_camera_uploads(report_path.with_name(report_path.name+".active.json"),result["camera_inventory"])
    active=report_path.with_name(report_path.name+".active.json")
    startup=report_path.with_name(report_path.name+".startup.csv")
    startup_rows=None
    # Only require the current startup schema if a new link is actually
    # reported; leave old standalone and legacy reports analyzable.
    if active.is_file() and active.stat().st_size<=2_000_000 and startup.exists():
        raw=json.loads(active.read_text(encoding="utf-8"))
        if any(isinstance(e,dict) and "startup_present_seq" in e
               for e in (raw.get("pass_trace") or {}).get("events",[])):
            from game_preflight import read_startup_rvas
            startup_rows=read_startup_rvas(startup)
    result["pass_trace"]=analyze_pass_trace(active,startup_rows=startup_rows)
    result["discovery_trace"]=analyze_pass_trace(report_path.with_name(report_path.name+".active.json"),"discovery_trace")
    result["late_trace"]=analyze_pass_trace(report_path.with_name(report_path.name+".active.json"),"late_trace")
    result["motion_matrix_sample"]=analyze_motion_matrix_sample(active)
    result["motion_binding_join"]=analyze_motion_binding_join(active,result["motion_matrix_sample"])
    result["frame_route_candidates"]=analyze_frame_routes(report_path.with_name(report_path.name+".active.json"),result["pass_trace"],result["late_trace"])
    result["surface_probe"]=analyze_surface_probe(report_path.with_name(report_path.name+".active.json"))
    result["present_intervals"]=analyze_present_intervals(report_path.with_name(report_path.name+".active.json"))
    from analyze_camera_samples import compare_reprojection_samples
    result["reprojection_evidence"]=compare_reprojection_samples(result["camera_inventory"],result["motion_matrix_sample"],result["surface_probe"])
    return result

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("report", type=Path)
    args = p.parse_args()
    try:
        print(json.dumps(analyze_files(args.report,Path(__file__).resolve().parent),indent=2,allow_nan=False))
    except (OSError,ValueError,KeyError,TypeError,csv.Error) as e:
        p.error(str(e))

if __name__ == "__main__":
    main()
