"""Offline staging only. No game writes, native installer execution or network."""
import argparse, json, pathlib, shutil, tempfile, xml.etree.ElementTree as ET, re, hashlib
from xml.parsers import expat
ROOT=pathlib.Path(__file__).resolve().parent.parent
SCHEMA=json.loads((ROOT/'settings/schema.json').read_text())
def defaults(): return {k:v['default'] for k,v in SCHEMA.items()}
def parse(text):
    if len(text)>16384: raise ValueError('settings too large')
    result=defaults(); seen=set()
    for line in text.splitlines():
        if not line.strip() or line.lstrip().startswith('#'): continue
        key,sep,value=line.partition('='); key=key.strip(); value=value.strip()
        if not sep or key not in SCHEMA or key in seen: raise ValueError('unknown/duplicate setting: '+key)
        seen.add(key); spec=SCHEMA[key]
        if spec['type']=='int':
            if not re.fullmatch(r'[0-9]{1,4}',value): raise ValueError(key)
            value=int(value)
            if not spec['min']<=value<=spec['max']: raise ValueError(key)
        elif value not in spec['values']: raise ValueError(key)
        result[key]=value
    return validate_settings(result)

def validate_settings(s):
    # Native callers can bypass the text parser. Enforce the same schema at
    # the shared backend boundary, with exact types (bool is not an int here).
    if not isinstance(s,dict) or s.keys()!=SCHEMA.keys():
        raise ValueError('settings must contain exactly the schema keys')
    result=dict(s)
    for key,spec in SCHEMA.items():
        value=result[key]
        if spec['type']=='int':
            if type(value) is not int or not spec['min']<=value<=spec['max']:
                raise ValueError(key)
        elif type(value) is not str or value not in spec['values']:
            raise ValueError(key)
    if result['hdr']!='off' and result['natural']=='on': raise ValueError('SDR FC4Natural incompatible with native HDR request')
    # Conservative project coexistence policy, not SDK limitations.
    if result['upscaler']!='native':
        if result['natural']=='on':raise ValueError('FC4Natural must remain off with DLSS/DLAA until post-processing is validated')
        if result['alpha_to_coverage'] in ('1','2'):raise ValueError('DLSS/DLAA cannot request forced AlphaToCoverage before foliage coverage is validated')
    if result['reflex']!='off' and result['gpu_buffered_frames']!='preserve':
        raise ValueError('Preserve GPU queue settings when requesting Reflex')
    return result

# Parent conditions affect the requested configuration only. They do not
# attest that a feature is supported or active in the actual game.
DEPENDENT_SETTINGS={
    'peak_nits':('hdr','scrgb'),'paper_white':('hdr','scrgb'),'ui_white':('hdr','scrgb'),
    'fov_scale_pct':('fov_mode','custom'),'ads_scale_pct':('ads_mode','custom'),
    'sharpness_pct':('natural','on'),'saturation_pct':('natural','on'),
}
# This is an offline capability report, not a native UI receiver or permission
# to activate a feature. The requested configuration remains round-trippable.
# Keep diagnostic game observations separate from release/native-menu readiness.
def setting_availability(s, activity):
    register=json.loads((ROOT/'docs/project-state.json').read_text(encoding='utf-8'))
    nodes={n['id']:n for n in register['dependency_nodes']}
    groups={}
    for group in register['settings_groups']:
        for key in group['keys']:
            if key in groups:raise ValueError('duplicate capability key: '+key)
            groups[key]=group
    if groups.keys()!=SCHEMA.keys():raise ValueError('incomplete capability register')
    out={}
    for key,value in s.items():
        group=groups[key]
        dependencies=list(group['depends'])
        # The group describes the final feature family. A native-size DLAA
        # trial does not depend on proving smaller render geometry; SR does.
        if key=='upscaler' and value in ('dlaa_k','dlaa_m'):
            dependencies=[d for d in dependencies if d!='resolution_geometry']
        blocked=[d for d in dependencies if nodes[d]['status']!='game_verified']
        # Only the FPS counter has a real diagnostic observation. Never
        # promote fps_latency or a backend/mock/staging result on that basis.
        observed=key=='fps_overlay' and value=='fps'
        out[key]={
            'requested':value,
            'status':'experimental' if observed else 'unavailable',
            'scope':'game_diagnostic_only' if observed else 'no_verified_game_effect_for_request',
            'native_menu_status':'unavailable',
            'native_menu_selectable':False,
            'applicable_to_request':activity[key]['applicable_to_request'],
            'requires':dependencies,
            'unverified_dependencies':blocked,
            'activation_allowed':False,
            'native_menu_bound':False,
            'evidence':('CI220 observed FPS overlay; no native-menu binding' if observed else group['status']),
        }
    return out

def setting_activity(s):
    s=validate_settings(s)
    result={}
    for key,value in s.items():
        requirement=DEPENDENT_SETTINGS.get(key)
        active=requirement is None or s[requirement[0]]==requirement[1]
        result[key]={'requested':value,'applicable_to_request':active,
                     'applicable_value':value if active else None,
                     'requires':dict([requirement]) if requirement else {},
                     'game_effect_verified':False}
    return result

def reconstruction_policy(s):
    temporal=s['upscaler']!='native'
    return {'requested':s['upscaler'],'effective':'native','activation_allowed':False,
            'required_at_activation':(['exclusive_primary_antialiasing','verified_scene_color_before_postfx','verified_jitter_depth_motion_exposure','scene_only_mip_bias','native_output_postfx_and_hud','native_fallback_and_history_reset'] if temporal else []),
            'native_aa_preserved_until_activation':True,'root_subresolution_quarantined':True,
            'target_primary_sample_count':1 if temporal else None,
            'target_primary_aa':'DLAA' if s['upscaler'] in ('dlaa_k','dlaa_m') else ('DLSS' if temporal else 'native'),
            'secondary_msaa_preserved_until_verified':True,
            'native_msaa_publication_replacement_verified':False,
            'mip0_detail_warning':temporal and s['mip0']=='reduced',
            'postfx_order_verified':False,'scene_sampler_binding_verified':False,
            'asset_modules_temporal_compatibility_verified':False,
            'selected_rebuild_temporal_blockers':[k for k in ('improved_graphics','e3_lighting','vibrant_water','dof_remover') if temporal and s[k]=='on']}

def settings_text(s): return ''.join(f'{k}={v}\n' for k,v in s.items())

def camera_plan(s):
    # The native profile exposes a multiplier, not a verified degree value.
    scale = f"{s['fov_scale_pct']/100:.2f}" if s['fov_mode']=='custom' else None
    return {'profile_scale':scale,
            'viewmodel_degrees':None if s['viewmodel_fov']=='preserve' else int(s['viewmodel_fov']),
            'action_fov_pending':s['action_fov']=='requested',
            'native_menu_bound':False,
            'engine_application_verified':False}

def profile_geometry(r,q):
    def dimensions(node):
        values=[node.get(k) for k in ('ResolutionX','ResolutionY')]
        if not all(v and re.fullmatch(r'[0-9]{1,5}',v) and int(v)>0 for v in values):
            return None
        return list(map(int,values))
    output,quality=dimensions(r),dimensions(q)
    return {'profile_resolution':output,'quality_resolution_fields':quality,
            'same_aspect_if_both_present':None if not output or not quality else output[0]*quality[1]==output[1]*quality[0],
            'aspect_ratio_raw':r.get('AspectRatio'),'widescreen_fov_raw':r.get('UseWidescreenFOV'),
            'fov_scale_raw':r.get('FOVScaleFactor'),
            'actual_render_resolution_verified':False}

def plan(s):
    s=validate_settings(s)
    activity=setting_activity(s)
    return {'requested':s,'setting_activity':activity,'setting_availability':setting_availability(s,activity),'runtime_effective':{'upscaler':'native','hdr':'off','reflex':'off','fps_overlay':'off'},
        'diagnostic_launch_args':{'on':['--fps'],'fps':['--fps-only'],'fps_latency':['--fps-only']}.get(s['fps_overlay'],[]),
        'fps_latency_pending':s['fps_overlay']=='fps_latency',
        'pending_engine_binding': [k for k in ('upscaler','hdr','reflex') if s[k] not in ('off','native')]+(['action_fov'] if s['action_fov']=='requested' else [])+(['ads_mode'] if s['ads_mode']=='custom' else []),
        'reconstruction_policy':reconstruction_policy(s),
        'performance_policy':{'queue_request':s['gpu_buffered_frames'],'mip0_request':s['mip0'],'motion_blur_request':s['motion_blur'],'tree_tessellation_request':s['tree_tessellation'],'engine_application_verified':False,'performance_gain_measured':False,'note':'Restart required; reduced mip0 may reduce texture detail. Queue depth trades latency against frame pacing; not Reflex.'},
        'camera':camera_plan(s),
        'input':{'ads_multiplier_request':s['ads_scale_pct']/100 if s['ads_mode']=='custom' else None,'engine_application_verified':False},
        'native_builder_flags': [v for k,v in [('improved_graphics','--graphics'),('weapons','--weapons'),('blood','--blood')] if s[k]=='on'],
        'golden_packages':[v for k,v in [('e3_lighting','E3 2014 Lighting.a3'),('vibrant_water','vibrantwater.a3'),('dof_remover','DOF Remover FC4.a3')] if s[k]=='on'],
        'dof_profile_merge':{'requested':s['dof_remover']=='on','source':('graphics' if s['improved_graphics']=='on' else 'stock_patch') if s['dof_remover']=='on' else None,'strategy':'pinned_profile_two_dof_fields_all_five_levels','game_effect_verified':False},
        'notes':'Archive modules require rebuild, conflict validation and restart. No automatic installation. DLSS/HDR/Reflex remain disabled; FPS is opt-in at diagnostic launch only.'}

ULTRA_FIELDS=('GeometryQuality','TerrainQuality','VegetationQuality','WaterQuality','EnvironmentQuality','PostFxQuality')
INDIVIDUAL_QUALITY=dict(zip(('geometry_quality','terrain_quality','vegetation_quality','water_quality','environment_quality','postfx_quality'),ULTRA_FIELDS))
PERFORMANCE_FIELDS={'gpu_buffered_frames':'GPUMaxBufferedFrames','motion_blur':'UseMotionBlur','tree_tessellation':'TreeTessellationLevel'}
PROFILE_FIELDS={'quality_preset','lighting_quality','alpha_to_coverage','texture','mip0','fov_mode','fov_scale_pct',*INDIVIDUAL_QUALITY,*PERFORMANCE_FIELDS}

def quality_overrides(s):
    q={k:'ultrahigh' for k in ULTRA_FIELDS} if s['quality_preset']=='ultra' else {}
    if s['lighting_quality']=='ultrahigh':q['LightingQuality']='ultrahigh'
    # Individual choices override the stock preset, never create missing fields.
    for key,attr in INDIVIDUAL_QUALITY.items():
        if s[key]!='preserve':q[attr]=s[key]
    r={'AlphaToCoverage':s['alpha_to_coverage']} if s['alpha_to_coverage']!='preserve' else {}
    for key,attr in PERFORMANCE_FIELDS.items():
        if s[key]!='preserve':r[attr]={'off':'0','on':'1'}.get(s[key],s[key])
    return r,q

def profile_nodes(raw):
    if len(raw)>2_000_000 or b'<!' in raw or b'\x00' in raw: raise ValueError('unsupported profile')
    tree=ET.fromstring(raw)
    renders=tree.findall('RenderProfile')
    if tree.tag!='GamerProfile' or len(renders)!=1: raise ValueError('ambiguous or unknown profile structure')
    r=renders[0]; customs=r.findall('CustomQuality')
    if len(customs)!=1: raise ValueError('ambiguous or unknown CustomQuality')
    qualities=customs[0].findall('quality')
    if len(qualities)!=1: raise ValueError('ambiguous or unknown quality')
    return tree,r,qualities[0]

# Only the two previously validated XML elements may be changed. Expat
# supplies actual byte offsets, not regex guesses at the element path.
# The bounded lexical scan is confined to the selected start tags.
_PROFILE_PATHS=(('GamerProfile','RenderProfile'),('GamerProfile','RenderProfile','CustomQuality','quality'))
_XML_ATTR=re.compile(rb"""[ \t\r\n]+([^ \t\r\n=/>]+)[ \t\r\n]*=[ \t\r\n]*(["'])(.*?)\2""",re.S)
_XML_END=re.compile(rb'[ \t\r\n]*(?:/?>)')

def _edit_profile_bytes(raw,changes,expected_tree):
    edits=[];stack=[];seen=set()
    parser=expat.ParserCreate(namespace_separator='}')
    def start(name,attrs):
        stack.append(name)
        path=tuple(stack)
        if path not in _PROFILE_PATHS:return
        if path in seen:raise ValueError('ambiguous profile edit path')
        seen.add(path)
        fields=changes[_PROFILE_PATHS.index(path)]
        if not fields:return
        pos=parser.CurrentByteIndex
        prefix=b'<'+path[-1].encode('ascii')
        if raw[pos:pos+len(prefix)]!=prefix:raise ValueError('unsupported profile start tag')
        pos+=len(prefix)
        found=set()
        while True:
            end=_XML_END.match(raw,pos)
            if end:
                missing=set(fields)-found
                # Quality=custom is the sole existing policy that may add
                # an attribute. All other requested fields must already exist.
                if missing:
                    if path!=_PROFILE_PATHS[0] or missing!={'Quality'} or 'Quality' in attrs:
                        raise ValueError('unmapped profile attribute')
                    edits.append((pos,pos,b' Quality="custom"'))
                break
            m=_XML_ATTR.match(raw,pos)
            if not m:raise ValueError('unsupported profile attribute syntax')
            key=m.group(1)
            # Requested values are fixed ASCII schema values, not XML text
            # supplied by an arbitrary caller.
            for field,value in fields.items():
                if key==field.encode('ascii'):
                    if field in found or field not in attrs:raise ValueError('ambiguous profile attribute')
                    if not re.fullmatch(r'[A-Za-z0-9.]+',value):raise ValueError('unsupported profile value')
                    edits.append((m.start(3),m.end(3),value.encode('ascii')))
                    found.add(field)
            pos=m.end()
    def end(name):
        if not stack or stack.pop()!=name:raise ValueError('invalid profile path')
    parser.StartElementHandler=start
    parser.EndElementHandler=end
    try:parser.Parse(raw,True)
    except expat.ExpatError as exc:raise ValueError('unsupported profile encoding or structure') from exc
    if seen!=set(_PROFILE_PATHS):raise ValueError('unmapped profile elements')
    # Apply from the end, so offsets remain valid and all other bytes survive.
    out=raw
    for first,last,value in sorted(edits,reverse=True):
        out=out[:first]+value+out[last:]
    actual,_,_=profile_nodes(out)
    # Independent semantic verification of the entire edited document against
    # the previously validated tree, including all unrelated elements.
    if ET.tostring(actual,encoding='utf-8')!=ET.tostring(expected_tree,encoding='utf-8'):
        raise ValueError('profile edit verification failed')
    return out

def transform_profile(s,raw):
    s=validate_settings(s)
    tree,r,q=profile_nodes(raw)
    # A preserve/no-op operation must not reserialize or change original XML formatting.
    before_render=dict(r.attrib);before_quality=dict(q.attrib)
    render_changes,quality_changes=quality_overrides(s)
    if s['texture']=='ultrahigh':quality_changes['TextureQuality']='ultrahigh'
    if s['mip0']!='preserve':render_changes['DisableLoadingMip0']={'full':'0','reduced':'1'}[s['mip0']]
    # Verify every explicit native field before editing any of them.
    for node,changes in ((r,render_changes),(q,quality_changes)):
        for key in changes:
            if key not in node.attrib:raise ValueError('profile does not expose '+key)
    camera=camera_plan(s)
    if camera['profile_scale'] is not None and 'FOVScaleFactor' not in r.attrib:
        raise ValueError('profile does not expose FOVScaleFactor')
    for node,changes in ((r,render_changes),(q,quality_changes)):
        for key,value in changes.items():node.set(key,value)
    if quality_changes:r.set('Quality','custom')
    if camera['profile_scale'] is not None:r.set('FOVScaleFactor',camera['profile_scale'])
    report=plan(s);report['profile_geometry']=profile_geometry(r,q)
    report['quality_staging']={'render_profile':render_changes,'custom_quality':quality_changes,'engine_application_verified':False}
    # Exact changed attributes, not merely requested values or engine acceptance.
    report['profile_edits']={
        'render_profile':{k:{'before':before_render.get(k),'after':v} for k,v in r.attrib.items() if before_render.get(k)!=v},
        'custom_quality':{k:{'before':before_quality.get(k),'after':v} for k,v in q.attrib.items() if before_quality.get(k)!=v},
        'engine_application_verified':False}
    changed=r.attrib!=before_render or q.attrib!=before_quality
    report['profile_bytes_changed']=changed
    report['profile_write_strategy']='targeted_attribute_bytes' if changed else 'unchanged'
    changes=[{k:v['after'] for k,v in report['profile_edits'][group].items()} for group in ('render_profile','custom_quality')]
    return (_edit_profile_bytes(raw,changes,tree) if changed else raw),report

def stage(s,profile,out):
    s=validate_settings(s)
    out=pathlib.Path(out).resolve()
    if out.exists(): raise FileExistsError(out)
    with pathlib.Path(profile).open('rb') as f:raw=f.read(2_000_001)
    transformed,report=transform_profile(s,raw)
    out.parent.mkdir(parents=True,exist_ok=True); tmp=pathlib.Path(tempfile.mkdtemp(prefix='.fc4-stage-',dir=out.parent))
    try:
        (tmp/'GamerProfile.xml').write_bytes(transformed)
        (tmp/'Enhanced.cfg').write_text(settings_text(s),encoding='ascii')
        (tmp/'plan.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
        if s['natural']=='on':
            (tmp/'reshade').mkdir(); shutil.copyfile(ROOT/'native-builder/reshade/FC4Natural.fx',tmp/'reshade/FC4Natural.fx')
            (tmp/'reshade/Enhanced-SDR.ini').write_text('Techniques=FC4Natural@FC4Natural.fx\nTechniqueSorting=FC4Natural@FC4Natural.fx\n\n[FC4Natural.fx]\nStrength='+str(s['sharpness_pct']/100)+'\nSaturation='+str(s['saturation_pct']/100)+'\n')
        tmp.rename(out)
    except BaseException:
        shutil.rmtree(tmp,ignore_errors=True); raise
    return out
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--settings',required=True);p.add_argument('--profile',required=True);p.add_argument('--output',required=True);a=p.parse_args()
    print(stage(parse(pathlib.Path(a.settings).read_text(encoding='utf-8')),a.profile,a.output))
