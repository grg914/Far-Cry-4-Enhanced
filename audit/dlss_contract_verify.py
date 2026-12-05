"""CPU-only evidence review. No GPU, DLL, game, or activation.
Historical summaries do not authenticate a real SDK submission. The optional
frame comparator tests numerical consistency of independently supplied inputs;
its result cannot establish that their attestation is true.
"""
import argparse
import hashlib
import json
import math
import pathlib
import struct
from game_preflight import resolve_linkage, REQUIRED, TXAA_NAME, TXAA_SHA
from analyze_camera_samples import compare_native_pair

AUDIT=pathlib.Path(__file__).resolve().parent
SOURCES=('dunia-temporal-ci306.json','dunia-provenance-ci268.json','dunia-txaa-functions-ci262.json','dunia-provenance-ci262.json','dunia-provenance-ci260.json','dunia-engine-sections-2026-12-04.json','dunia-engine-functions-2026-12-04.json','dunia-provenance-ci255.json','dunia-txaa-callsites-2026-12-04.json','dunia-engine-linkage-2026-12-04.json','dunia-publication-ci220.json','dunia-startup-ci231.json',
         'dunia-v055-focused.json','dunia-v053-focused.json',
         'dunia-v051-focused.json','dunia-v051-route-evidence.json',
         'dunia-v046-campaign.json','dunia-v044-capture.json',
         'dunia-original-source-audit.json','txaa-modes.json')
RULES=('jitter_pixels','unjittered_matrices','motion_scale','depth_inverted','exposure','mip_bias')
MISSING={
    'jitter_pixels':'Actual geometry raster projection and same-frame SDK jitter in render pixels',
    'unjittered_matrices':'Independent unjittered reference and all matrices submitted to SDK',
    'motion_scale':'Motion producer units, sign, extent, jitter flag and actual SDK mvecScale',
    'depth_inverted':'Same-frame bound depth near/far correspondence and actual depthInverted',
    'exposure':'Actual scene encoding, pre-exposure, exposure mode/value and same-frame resource',
    'mip_bias':'Native and effective per-material sampler LOD bias and selected policy'}
def status(value,scope,**details):
    return {'status':'unknown' if value is None else ('proven' if value else 'violated'),
            'scope':scope,**details}

def finite(v):
    return type(v) in (int,float) and math.isfinite(v)

def pair(v):
    return isinstance(v,(tuple,list)) and len(v)==2 and all(finite(x) for x in v)

def dims(v):
    return pair(v) and all(type(x) is int and 0<x<=16384 for x in v)

def close(x,y):
    return finite(x) and finite(y) and math.isclose(x,y,rel_tol=1e-6,abs_tol=1e-7)

def same_pair(x,y):
    return pair(x) and pair(y) and all(close(a,b) for a,b in zip(x,y))

def expected_motion_scale(units,extent,previous_minus_current,y_down):
    if not dims(extent) or type(previous_minus_current) is not bool or type(y_down) is not bool:
        raise ValueError('Invalid motion convention')
    w,h=extent
    scale={'normalized':(1.,1.),'pixels':(1./w,1./h),'ndc':(.5,.5)}
    if units not in scale:raise ValueError('Unknown motion units')
    x,y=scale[units]
    if not previous_minus_current:x,y=-x,-y
    if not y_down:y=-y
    return x,y

def object_motion_uv(previous_clip_xyw,current_pixel_xy,viewport_reciprocal,motion_offset_pixels):
    """Independent CPU reference of observed object-motion coordinate semantics.
    Inputs are supplied, not authenticated GPU values. No jitter policy inferred.
    """
    if (not isinstance(previous_clip_xyw,(tuple,list)) or len(previous_clip_xyw)!=3 or
        not all(finite(v) for v in previous_clip_xyw) or not previous_clip_xyw[2] or
        not all(pair(v) for v in (current_pixel_xy,viewport_reciprocal,motion_offset_pixels)) or
        not all(0<v<=1 for v in viewport_reciprocal)):
        raise ValueError("Invalid object motion coordinates")
    x,y,w=previous_clip_xyw
    previous=(.5+x/(2*w),.5-y/(2*w))
    current=tuple((p-o)*s for p,o,s in zip(current_pixel_xy,motion_offset_pixels,viewport_reciprocal))
    result=tuple(a-b for a,b in zip(previous,current))
    if not pair(result):raise ValueError("Nonfinite motion")
    return result

def mip_reference(native_bias,render,output,epsilon):
    """Reference recommendation, not a blanket material or DLAA override."""
    if not dims(render) or not dims(output) or not finite(native_bias) or not finite(epsilon):
        raise ValueError('Invalid LOD bias inputs')
    if render[0]>output[0] or render[1]>output[1] or render[0]*output[1]!=render[1]*output[0]:
        raise ValueError('Reference requires matching aspect and no supersampling')
    return native_bias+math.log2(render[0]/output[0])-1.+epsilon

def matrix_set_equal(actual,reference):
    names=('cameraViewToClip','clipToCameraView','clipToPrevClip','prevClipToClip')
    if not isinstance(actual,dict) or not isinstance(reference,dict):return False
    for name in names:
        a,b=actual.get(name),reference.get(name)
        if not isinstance(a,list) or not isinstance(b,list) or len(a)!=16 or len(b)!=16:return False
        if not all(close(x,y) for x,y in zip(a,b)):return False
    return True

def check_frame(observations):
    """Three-valued checks for explicit, independently attested observations.
    All results have input-record scope; not a real-game/SDK attestation.
    Missing evidence is unknown, not success or violation.
    """
    def check(name,required,fn):
        row=observations.get(name)
        if not isinstance(row,dict) or row.get('independently_verified') is not True or row.get('same_frame') is not True or any(k not in row for k in required):
            return status(None,'supplied_record',missing=MISSING[name])
        try:ok=bool(fn(row))
        except (ValueError,TypeError,KeyError,OverflowError):ok=False
        return status(ok,'supplied_record',reference=row.get('reference'),game_effect_verified=False)
    def jitter(r):
        return (r['units']=='render_pixels' and pair(r['raster']) and
                all(abs(v)<=.5 for v in r['raster']) and same_pair(r['raster'],r['sdk']))
    def motion(r):
        return (type(r['vectors_jittered']) is bool and type(r['sdk_jittered']) is bool and
                r['vectors_jittered']==r['sdk_jittered'] and
                same_pair(r['scale'],expected_motion_scale(r['units'],r['extent'],r['previous_minus_current'],r['y_down'])))
    def depth(r):
        n,z,flag=r['near'],r['far'],r['flag']
        return finite(n) and finite(z) and 0<=n<=1 and 0<=z<=1 and n!=z and type(flag) is bool and flag==(n>z)
    def exposure(r):
        if r['encoding_verified'] is not True or r['pre_exposure_verified'] is not True or not finite(r['pre_exposure']) or r['pre_exposure']<=0:return False
        if r['mode']=='auto':return r['sdk_auto'] is True
        return (r['mode']=='texture' and r['sdk_auto'] is False and r['extent']==[1,1] and
                finite(r['value']) and r['value']>0)
    def mip(r):
        # A separately approved material policy can choose a different target.
        target=r['policy_target']
        return finite(target) and close(r['effective_bias'],target)
    return {
        'jitter_pixels':check('jitter_pixels',('units','raster','sdk'),jitter),
        'unjittered_matrices':check('unjittered_matrices',('sdk','reference_matrices'),lambda r:matrix_set_equal(r['sdk'],r['reference_matrices'])),
        'motion_scale':check('motion_scale',('units','extent','previous_minus_current','y_down','scale','vectors_jittered','sdk_jittered'),motion),
        'depth_inverted':check('depth_inverted',('near','far','flag'),depth),
        'exposure':check('exposure',('encoding_verified','pre_exposure_verified','pre_exposure','mode','sdk_auto'),exposure),
        'mip_bias':check('mip_bias',('policy_target','effective_bias'),mip)}

def read_sources(root):
    data={};hashes={};errors={}
    for name in SOURCES:
        try:
            with (root/name).open('rb') as file:raw=file.read(4*1024*1024+1)
            if len(raw)>4*1024*1024:raise ValueError('Evidence too large')
            value=json.loads(raw)
            if not isinstance(value,dict):raise ValueError('Expected evidence object')
            data[name]=value;hashes[name]=hashlib.sha256(raw).hexdigest()
        except (OSError,ValueError,UnicodeError) as exc:errors[name]=str(exc)
    return data,hashes,errors

def ci306_numeric_finding(report):
    """Recompute a bounded archived numerical comparison; no SDK proof."""
    scope="CI306 nine sampled camera-fallback points only"
    try:
        if (report["schema"]!=1 or report["ci"]["number"]!=306 or
            report["scope"]!="derived_ci306_actual_game_diagnostic_and_independent_cpu_numerical_comparison"):
            raise ValueError("unmatched diagnostic scope")
        w,h=report["extent"]
        if not dims([w,h]):raise ValueError("invalid extent")
        a,b,c=report["motion"]["ordinals"]
        if any(type(x) is not int for x in (a,b,c)) or not 0<a==b-1==c-2:
            raise ValueError("invalid route")
        n=report["numeric_inputs"];m=n["matrix_words"];d=n["depth"];v=n["corrected_motion_uv"];u=n["incoming_motion_uv"]
        for values,count in ((m,16),(d,9),(v,18),(u,18)):
            if not isinstance(values,list) or len(values)!=count or not all(finite(x) for x in values):
                raise ValueError("invalid numeric inputs")
        if not all(0<=x<=1 for x in d):raise ValueError("invalid depth")
        coords=[((2*x+1)*w//6,(2*y+1)*h//6) for y in range(3) for x in range(3)]
        surface={"state":3,"native_split":True,"extent":[w,h],"ordinals":[a,b,c,0,0],
            "pair_samples":[{"x":x,"y":y,"depth":d[i],"motion":v[2*i:2*i+2]} for i,(x,y) in enumerate(coords)],
            "incoming_motion_samples":[{"x":x,"y":y,"motion":u[2*i:2*i+2]} for i,(x,y) in enumerate(coords)]}
        comparison=compare_native_pair(None,{"state":3,"command_ordinal":b,"matrix_words":m},surface)
        if comparison is None:raise ValueError("no numerical comparison")
        camera=comparison["incoming_branch_summary"]["camera"]
        quant=comparison["camera_fp16_quantization_candidates"]
        # Scope: nonstationary camera points agree with the candidate
        # quantization; not a general accuracy threshold for SDK activation.
        agree=(camera["sample_count"]==9 and camera["nontrivial_motion_candidate"] and
               quant["components"]==18 and quant["toward_zero_matches"]==18)
        return status(agree,scope,source="dunia-temporal-ci306.json",samples=camera["sample_count"],
            max_residual_px=camera["max_abs_error_render_pixels"],
            peak_predicted_component_px=camera["max_predicted_component_render_pixels"],
            quantization=quant,object_samples=comparison["incoming_branch_summary"]["object_passthrough"]["sample_count"],
            actual_sdk_submission_verified=False,activation_allowed=False)
    except (KeyError,TypeError,ValueError,OverflowError,IndexError,struct.error):
        return status(None,scope,actual_sdk_submission_verified=False,activation_allowed=False)

def review(root=AUDIT):
    data,hashes,errors=read_sources(pathlib.Path(root))
    def get(name,*keys):
        v=data.get(name,{})
        for key in keys:
            if not isinstance(v,dict):return None
            v=v.get(key)
        return v
    rules=check_frame({})
    for name in RULES:rules[name]['scope']='actual_game_sdk_contract'
    scoped={'ci306_camera_motion_numeric':ci306_numeric_finding(data.get('dunia-temporal-ci306.json',{}))}
    # Recompute near/far depth from the recorded projection words. This is
    # proof about that matrix only, not the bound texture or geometry shader.
    try:
        c=data['dunia-v051-focused.json']['camera']
        m=struct.unpack('>16f',bytes.fromhex(c['projection_words']))
        n,f=c['near_candidate'],c['far_candidate']
        sign=c['view_z_sign_candidate']
        if not all(finite(x) for x in (*m,n,f)) or not 0<n<f or sign not in (-1,1):
            raise ValueError('Invalid projection candidate')
        def z_at(d):
            z=sign*d
            # Captured column-major storage of the row-vector transform:
            # clip_z = column 2 dot (0,0,z,1), clip_w = column 3 dot it.
            # The capture groups the words by output component.
            return (m[10]*z+m[11])/(m[14]*z+m[15])
        near,far=z_at(n),z_at(f)
        scoped['projection_candidate_reversed_z']=status(abs(near-1)<1e-5 and abs(far)<1e-5,'recorded_matrix_only',source='dunia-v051-focused.json camera',near_depth=near,far_depth=far)
    except (KeyError,ValueError,TypeError,struct.error,ZeroDivisionError):
        scoped['projection_candidate_reversed_z']=status(None,'recorded_matrix_only')
    try:
        chains=data['dunia-startup-ci231.json']['observed_factory_chains']
        ids={(c['device'],c['window']) for c in chains}
        chains_count=len({c['chain'] for c in chains})
        scoped['device_window_unique_selector']=status(len(ids)==chains_count,'CI231 observed chains only',chains=chains_count,device_window_pairs=len(ids),source='dunia-startup-ci231.json')
    except (KeyError,TypeError):
        scoped['device_window_unique_selector']=status(None,'CI231 observed chains only')
    try:
        current=data['dunia-provenance-ci255.json']
        created={c['id'] for c in current['factory_chains']}
        presents=[p for p in current['present_calls'] if p['event']=='present_enter' and p['flags']==0]
        by_chain={p['chain']:p['return_rva'] for p in presents}
        # Evaluate only complete observed normal-entry coverage; no inference
        # from absent successes or diagnostic selection.
        unique=(len(set(by_chain.values()))==len(created)
                if created and created==set(by_chain) else None)
        scoped['present_caller_unique_selector']=status(unique,'CI255 observed normal Present entries only',
            chains=len(created),distinct_return_rvas=len(set(by_chain.values())),
            source='dunia-provenance-ci255.json')
    except (KeyError,TypeError,ValueError):
        scoped['present_caller_unique_selector']=status(None,'CI255 observed normal Present entries only')
    try:
        functions=data['dunia-engine-functions-2026-12-04.json']
        locations=functions['caller_locations']
        if functions['hashes']!={**REQUIRED,TXAA_NAME:TXAA_SHA} or {r['return_rva'] for r in locations}!={0x185fc5,0x1931cb,0x193488,0x196b8f} or len(locations)!=4:
            raise ValueError('unmatched report')
        mapped=sum(r['executable'] is True and bool(r['runtime_functions']) for r in locations)
        scoped['disk_unwind_mapping_complete']=status(mapped==len(locations),'prior parser and reported pinned disk images only',
            mapped=mapped,observed=len(locations),source='dunia-engine-functions-2026-12-04.json')
    except (KeyError,TypeError,ValueError):
        scoped['disk_unwind_mapping_complete']=status(None,'prior parser and reported pinned disk images only')
    try:
        sections=data['dunia-engine-sections-2026-12-04.json']
        section=sections['section']; locations=sections['caller_locations']
        if sections['hashes']!={**REQUIRED,TXAA_NAME:TXAA_SHA} or len(locations)!=4 or {r['return_rva'] for r in locations}!={0x185fc5,0x1931cb,0x193488,0x196b8f}:
            raise ValueError('unmatched section report')
        covered=sum(r['section_classification']=='virtual_only' and r['file_backed'] is False and
                    section['rva']<=r['return_rva']-1<section['rva']+section['virtual_size'] and
                    section['raw_size']==0 and section['execute_flag'] is True for r in locations)
        ranges=sum(len(r['unwind_range_candidates_without_code_mapping'])==1 and
                   r['unwind_range_candidates_without_code_mapping'][0]['begin_rva']<=r['return_rva']-1<
                   r['unwind_range_candidates_without_code_mapping'][0]['end_rva'] for r in locations)
        scoped['caller_virtual_only']=status(covered==4,'reported pinned disk section metadata only',
            covered=covered,observed=4,raw_size=section['raw_size'])
        scoped['unwind_candidates_without_code']=status(ranges==4,'reported unwind coverage only, no instruction mapping',
            mapped=ranges,observed=4)
    except (KeyError,TypeError,ValueError):
        scoped['caller_virtual_only']=status(None,'reported pinned disk section metadata only')
        scoped['unwind_candidates_without_code']=status(None,'reported unwind coverage only, no instruction mapping')
    try:
        capture=data['dunia-provenance-ci260.json']
        rows=capture['coverage'];last=rows[-1]
        if not rows or last['present']!=14400:raise ValueError('unexpected coverage prefix')
        scoped['ci260_follow_coverage_complete']=status(last['chain_changes']>=capture['observed_chain_follow_events'],
            'CI260 recorded diagnostic checkpoints only',recorded_changes=last['chain_changes'],
            observed_follow_events=capture['observed_chain_follow_events'])
        scoped['ci260_matching_bind_observed']=status(last['matched_binds']>0,
            'CI260 recorded bind prefix only',known_creations=last['known_txaa_creations'],
            examined_binds=last['examined_binds'],matched_binds=last['matched_binds'])
    except (KeyError,TypeError,ValueError,IndexError):
        scoped['ci260_follow_coverage_complete']=status(None,'CI260 recorded diagnostic checkpoints only')
        scoped['ci260_matching_bind_observed']=status(None,'CI260 recorded bind prefix only')
    try:
        capture=data['dunia-provenance-ci262.json']
        rows=capture['coverage']; baseline,last=rows[0],rows[-1]
        samples=capture['stack_samples']
        signatures=[tuple((f['depth'],f['module'],f['return_rva']) for f in s['frames']) for s in samples]
        valid=(capture['user_marker_observed'] is True and capture['txaa_marker_requested'] is True and
               len(rows)>1 and baseline['examined_binds']==0 and last['examined_binds']>0 and
               last['chain_changes']>=capture['observed_chain_follow_events'] and
               capture['all_logs_same_process'] is True and capture['stack_and_coverage_same_render_thread'] is True)
        scoped['ci262_marker_coverage']=status(valid,'CI262 user-marker diagnostic window only',
            checkpoints=len(rows),examined_binds=last['examined_binds'],chain_changes=last['chain_changes'])
        consistent=(valid and len(samples)==last['stack_attempts']==8 and
                    [s['sample'] for s in samples]==list(range(1,9)) and
                    all(s['mode']==0 for s in samples) and
                    all(a['ordinal']<b['ordinal'] for a,b in zip(samples,samples[1:])) and
                    sum(len(s['frames']) for s in samples)==capture['txaa_stack_rows'] and
                    len(set(signatures))==1 and
                    last['matched_binds']==last['checked_draws']==8 and last['mismatched_draws']==0 and
                    any(m=='txaa' and r==15023 for _,m,r in signatures[0]))
        scoped['ci262_txaa_draw_stack']=status(consistent,'CI262 matched direct draw hook and module return PCs only',
            samples=len(samples),distinct_stacks=len(set(signatures)),txaa_return_rva=15023 if consistent else None)
    except (KeyError,TypeError,ValueError,IndexError):
        scoped['ci262_marker_coverage']=status(None,'CI262 user-marker diagnostic window only')
        scoped['ci262_txaa_draw_stack']=status(None,'CI262 matched direct draw hook and module return PCs only')
    try:
        mapped=data['dunia-txaa-functions-ci262.json']
        capture=data['dunia-provenance-ci262.json']
        if mapped['hashes']!={**REQUIRED,TXAA_NAME:TXAA_SHA}:raise ValueError('unmatched build')
        frames=mapped['frames']
        samples=capture['stack_samples']
        signature=lambda fs:tuple((r['depth'],r['module'],r['return_rva']) for r in fs)
        consistent=(mapped['sample_count']==mapped['identical_mapping_count']==mapped['resolve_range_candidate_count']==len(samples)==8
                    and mapped['same_process_logs'] is True
                    and mapped['sample_ordinals']==[s['ordinal'] for s in samples]
                    and all(s['mode']==mapped['mode']==0 and signature(s['frames'])==signature(frames) for s in samples)
                    and len(frames)==11)
        tx=[r for r in frames if r['module']=='txaa']
        resolve=(consistent and len(tx)==1 and tx[0]['section_classification']=='file_backed_executable'
                 and tx[0]['file_backed'] is True and tx[0]['range']['begin_rva']==mapped['resolve_export_rva']==0x3820
                 and tx[0]['range']['begin_rva']<=tx[0]['return_rva']-1<tx[0]['range']['end_rva'])
        scoped['ci262_resolve_unwind_membership']=status(resolve,'CI262 reported exact-build unwind membership, not ABI or decoded call',
            samples=mapped['resolve_range_candidate_count'],return_rva=tx[0]['return_rva'] if len(tx)==1 else None)
        fc=[r for r in frames if r['module']=='fc64']
        scoped['ci262_engine_virtual_only']=status(consistent and len(fc)==10 and all(
            r['section_classification']=='virtual_only' and r['file_backed'] is False
            and r['range']['begin_rva']<=r['return_rva']-1<r['range']['end_rva'] for r in fc),
            'CI262 reported engine unwind leads, no file-backed code',ranges=len(fc))
        variants=data['txaa-modes.json']
        if variants['source_sha256']!=TXAA_SHA:raise ValueError('unmatched shader inventory')
        modes={m['mode']:m for m in variants['shader_variants']}
        dx=modes[mapped['mode']]['dxbc']
        no_inputs=(dx['constant_buffers']==0 and dx['bindings']==[])
        scoped['ci262_observed_mode_resource_free']=status(consistent and no_inputs,
            'CI262 mode identity and exact-build static DXBC declarations only',mode=mapped['mode'],
            declared_bindings=len(dx['bindings']),constant_buffers=dx['constant_buffers'])
    except (KeyError,TypeError,ValueError,IndexError):
        for key in ('ci262_resolve_unwind_membership','ci262_engine_virtual_only','ci262_observed_mode_resource_free'):
            scoped.setdefault(key,status(None,'CI262 report and static shader metadata'))
    try:
        capture=data['dunia-provenance-ci268.json']
        samples=capture['stack_samples']
        binds=capture['examined_binds'];matches=capture['matched_binds'];draws=capture['checked_draws']
        consistent=(capture['user_marker_observed'] is True and capture['all_logs_same_process'] is True and
                    capture['stack_and_coverage_same_render_thread'] is True and
                    len(binds)==len(matches)==len(draws)==len(capture['coverage_checkpoints'])>1 and
                    binds[0]==matches[0]==draws[0]==0 and
                    all(0<=d<=m<=b for b,m,d in zip(binds,matches,draws)) and
                    all(a<=b for series in (binds,matches,draws) for a,b in zip(series,series[1:])) and
                    capture['mismatched_draws']==capture['context_conflict']==0 and
                    capture['exact_stack_view_join'] is True and
                    len(samples)==capture['stack_attempts']==capture['view_rows']==2 and
                    all(s['mode']==0 for s in samples))
        scoped['ci268_mode0_bound_views']=status(consistent,'CI268 archived descriptor samples only; no declared mode0 inputs',
            examined_binds=binds[-1],matched_draws=draws[-1],sample_modes=[s['mode'] for s in samples],
            views=capture['views'],mode_histogram_available=False,resource_consumption_verified=False)
    except (KeyError,TypeError,ValueError,IndexError):
        scoped['ci268_mode0_bound_views']=status(None,'CI268 archived descriptor samples only')
    bands=get('dunia-v055-focused.json','spatial','visual_persistent_bands_user_reported')
    root_on=get('dunia-v055-focused.json','phase','requested','render','EnableSubResolution')
    scoped['root_subresolution_no_bands']=status(False if bands is True and root_on=='1' else None,'v0.55 user observation, not DLSS',source='dunia-v055-focused.json')
    route=get('dunia-v051-route-evidence.json','motion_descriptor')
    points=get('dunia-v055-focused.json','findings','points')
    residual=None
    if isinstance(points,list) and points and all(isinstance(p,dict) and pair(p.get('error_render_pixels')) for p in points):
        residual=max(abs(v) for p in points for v in p['error_render_pixels'])
    pairs=get('dunia-publication-ci220.json','ordinal_triplets')
    separation=[p[2]-p[1] for p in pairs] if isinstance(pairs,list) and all(isinstance(p,list) and len(p)==4 and all(type(x) is int for x in p) for p in pairs) else []
    linkage=None
    try:
        report=data['dunia-engine-linkage-2026-12-04.json']
        if report['hashes']=={**REQUIRED,TXAA_NAME:TXAA_SHA}:
            linkage=resolve_linkage(report)
    except (KeyError,ValueError,TypeError):
        pass
    callsites=data.get('dunia-txaa-callsites-2026-12-04.json',{})
    valid_sites=(callsites.get('hashes')=={**REQUIRED,TXAA_NAME:TXAA_SHA} and callsites.get('resolve_symbol')=='TxaaResolveDX' and callsites.get('txaa_iat_slots')==[0x470e070] and isinstance(callsites.get('txaa_iat_reference_candidates'),list))
    txaa={'iat_slot_rva':0x470e070 if valid_sites else None,
          'direct_iat_encoding_candidates':len(callsites['txaa_iat_reference_candidates']) if valid_sites else None,
          'static_linkage':status(None if linkage is None else linkage['resolve_static_linkage_candidate'],
                 'user exact-build static report only',symbol='TxaaResolveDX',
                 report='dunia-engine-linkage-2026-12-04.json'),
          'public_resolve_call':status(None,'historical API call coverage',missing='Exact-build ABI and observed TxaaResolveDX call with caller and frame identity'),
          'dll_sha256':get('txaa-modes.json','source_sha256'),'static_variants':get('txaa-modes.json','dxbc_table_count'),
          'mode0_draw_episodes_v044':get('dunia-v044-capture.json','txaa_mode0_draw_episodes'),
          'aa_off_draw_episodes_v046':get('dunia-v046-campaign.json','aa_off','txaa_draw_episodes'),
          'ci255_stack_rows':get('dunia-provenance-ci255.json','txaa_stack_rows'),
          'ci255_stack_ready_reported':get('dunia-provenance-ci255.json','txaa_provenance_ready_reported'),
          'arguments_observed':[]}
    return {'schema':1,'source_sha256':hashes,'source_errors':errors,'rules':rules,'scoped_findings':scoped,
            'leads':{'motion_descriptor':route,'recorded_motion_residual_max_px':residual,
                     'recorded_motion_points':len(points) if isinstance(points,list) else 0,
                     'ci220_resolve_to_compose_ordinals':separation,
                     'ci220_last_writer_verified':get('dunia-publication-ci220.json','last_writer_verified'),
                     'v055_actual_raster_jitter_verified':get('dunia-v055-focused.json','findings','actual_raster_jitter_verified'),
                     'v055_aa_profile_request':get('dunia-v055-focused.json','phase','requested','render','AntiAliasingMode')},
            'txaa':txaa,'actual_sdk_submission_verified':False,'game_effect_verified':False,'activation_allowed':False}

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--audit-dir',type=pathlib.Path,default=AUDIT)
    p.add_argument('--output',type=pathlib.Path)
    a=p.parse_args();r=review(a.audit_dir);payload=json.dumps(r,indent=2,allow_nan=False)+'\n'
    if a.output:
        with a.output.open('x',encoding='utf-8') as f:f.write(payload)
    else:print(payload,end='')
    raise SystemExit(1 if r['source_errors'] else 0)
