"""Build selected native resources into a NEW staging folder; never install."""
import argparse, hashlib, importlib.util, json, pathlib, shutil, tempfile, sys, re
from stage import parse,plan,ROOT
spec=importlib.util.spec_from_file_location('native_builder',ROOT/'native-builder/build.py')
b=importlib.util.module_from_spec(spec);spec.loader.exec_module(b)
# Reuse the already verified ASCII FAT path-key algorithm; no second CRC implementation.
key_spec=importlib.util.spec_from_file_location('fc4_resource_key',ROOT/'audit/feu_menu_sources.py')
key_module=importlib.util.module_from_spec(key_spec);key_spec.loader.exec_module(key_module)
view_spec=importlib.util.spec_from_file_location('fc4_viewmodel',ROOT/'native-builder/viewmodel.py')
view=importlib.util.module_from_spec(view_spec);view_spec.loader.exec_module(view)
def cross_archive_overlap(s,names):
    """Manifest-only correlation. A hexadecimal filename is a candidate key,
    not a proven installer mapping. Equal digests cover only audited bytes."""
    lookup={p['name']:p for p in b.G['packages']}
    selected_native=[name for name,option in (('graphics','improved_graphics'),('weapons','weapons')) if s[option]=='on']
    matches=[];unmapped=[];indirect=[]
    blood=None
    if s['blood']=='on':
        if key_module.name_key(b.BLOOD_PATH)!=b.BLOOD_KEY:raise ValueError('Blood path key mismatch')
        for module in ['base',*selected_native]:
            if b.BLOOD_KEY in b.M['entries'][module]:raise ValueError('Unexpected native overlap for Blood: '+module)
        blood={'key':b.BLOOD_KEY,'path':b.BLOOD_PATH,'package':b.BLOOD_PACKAGE,'package_sha256':b.M['blood'],'resource_sha256':b.BLOOD_RESOURCE_SHA,'original_archive':'common','native_manifest_collision':False,'game_effect_verified':False}
    for name in names:
        if name not in lookup or not lookup[name]['eligible']:
            raise ValueError('unapproved package: '+name)
        for item in lookup[name]['files']:
            path=item['path'].replace('\\','/')
            lower=path.casefold()
            if lower.startswith('info'):
                if lower!='info.xml':indirect.append({'package':name,'path':path})
                continue
            if lower.endswith(('.jpg','.jpeg','.png')):continue
            keys={}
            try:keys[key_module.name_key(path)]='ascii_path_crc'
            except UnicodeEncodeError:pass
            # Installer may translate a raw resource filename; never infer
            # precedence or decoded semantics from a candidate key alone.
            match=re.match(r'^([0-9a-fA-F]{16})\.',path.rsplit('/',1)[-1])
            if match:keys[match.group(1).lower()]='hex_filename_candidate'
            if s['dof_remover']=='on' and name!=b.DOF_PACKAGE and b.DOF_PROFILE_KEY in keys:
                raise ValueError('Additional package may override selected DOF profile: '+name)
            if blood is not None and b.BLOOD_KEY in keys:
                raise ValueError('Additional package may override selected Blood resource: '+name)
            found=False
            for key,mapping in keys.items():
                for module in ['base',*selected_native]:
                    digest=b.M['entries'][module].get(key)
                    if digest is None:continue
                    found=True
                    changed=module!='base' and key in b.M['delta'][module]
                    matches.append({'package':name,'path':path,'key':key,'mapping':mapping,
                                    'native_source':module,'native_delta':changed,
                                    'package_sha256':item['sha256'],'native_sha256':digest,
                                    'same_audited_digest':item['sha256']==digest,
                                    'unresolved_selected_overlap':changed and item['sha256']!=digest})
            if not found:unmapped.append({'package':name,'path':path})
    return {'matches':matches,'unmapped_resources':unmapped,'indirect_metadata':indirect,
            'blood_not_inspected':False,'blood_resource':blood,'engine_precedence_verified':False,
            'semantic_compatibility_verified':False,
            'blocking_candidates':[m for m in matches if m['unresolved_selected_overlap']]}
def selected_golden(src,names,out,*,consume=(),consumed=None,inspected=None):
    # One shared conflict domain and one source verification for all selections.
    b.require(src,b.M['golden']); lookup={p['name']:p for p in b.G['packages']}; paths={}; count=0
    selected=[]
    consume=set(consume)
    if not consume.issubset({b.DOF_PACKAGE,view.PACKAGE}) or not consume.issubset(names):
        raise ValueError('invalid consumed package selection')
    for name in names:
        p=lookup[name]
        if not p['eligible'] or pathlib.Path(name).name!=name: raise ValueError('unapproved package')
        if name in selected:raise ValueError('duplicate package: '+name)
        selected.append(name)
        for item in p['files']:
            k=item['path'].casefold()
            if k.startswith('info') or k.endswith(('.jpg','.jpeg','.png')):continue
            if k in paths and paths[k]!=item['sha256']:raise ValueError('direct path conflict: '+k)
            paths[k]=item['sha256']
    with src.open('rb') as f:
        for name in selected:
            p=lookup[name]
            f.seek(p['offset']);data=f.read(p['size'])
            digest=hashlib.sha256(data).hexdigest()
            if digest!=p['sha256']:raise ValueError('package hash mismatch')
            if inspected is not None and name==view.PACKAGE:inspected[name]=data
            if name in consume:
                expected=b.DOF_PACKAGE_SHA if name==b.DOF_PACKAGE else view.PACKAGE_SHA
                if digest!=expected:raise ValueError('Consumed package source hash mismatch')
                if consumed is not None:consumed[name]=data
                continue # Intended fields are merged into the native archive.
            with (out/name).open('xb') as dest:dest.write(data)
            count+=1
    return count
def rebuild(s,a):
    import runpy
    vehicle=runpy.run_path(str(ROOT/'native-builder/vehicle_fov.py'))
    vehicle_levels=vehicle['selected'](getattr(a,'vehicle_fov',None),getattr(a,'mount_fov',None))
    p=plan(s);out=pathlib.Path(a.output).resolve()
    if out.exists():raise FileExistsError(out)
    for key in ('graphics','weapons','blood'):
        enabled='--'+key in p['native_builder_flags']
        if enabled and not getattr(a,key):raise ValueError('Missing input: '+key)
    if p['golden_packages'] and not a.golden:raise ValueError('Missing Golden Path container')
    names=list(p['golden_packages'])
    if s['viewmodel_fov']!='preserve' and a.golden:names.append(view.PACKAGE)
    if vehicle_levels and (names or s['improved_graphics']=='on' or s['weapons']=='on' or s['blood']=='on'):
        raise ValueError('Vehicle FOV currently supports stock or stock + Viewmodel only; other modules unverified')
    if vehicle_levels and out.is_relative_to(pathlib.Path(a.base).resolve().parent):
        raise ValueError('Vehicle FOV requires new staging outside the game folder')
    sharper_sights=getattr(a,'sharper_sights',None)
    if sharper_sights:
        # Other Golden Path selections may contain indirect replacement
        # metadata not represented by their ZIP filenames. Keep separate.
        if names or s['weapons']=='on':
            raise ValueError('Sharper Sights requires no Weapons or separate Golden packages')
        if out.is_relative_to(pathlib.Path(a.base).resolve().parent):
            raise ValueError('Sharper Sights requires staging outside the game folder')
    detail_mip0=getattr(a,'detail_mip0',False)
    terrain_detail=getattr(a,'terrain_detail',False)
    # This protects explicit temporal requests in this selected builder only.
    # The private direct launcher has separate mode selection and is not bound
    # to this plan. Never call these rules proof of live compatibility.
    if s['upscaler']!='native' and any(s[k]=='on' for k in ('improved_graphics','e3_lighting','vibrant_water','dof_remover')):
        raise ValueError('Unqualified render-profile/material module with DLSS/DLAA request')
    if terrain_detail and s['upscaler']!='native':
        raise ValueError('Terrain detail requires separate native test before temporal coexistence')
    if detail_mip0 or terrain_detail:
        if names or s['improved_graphics']=='on':
            raise ValueError('Material detail requires the unmodified stock render profile')
        if detail_mip0 and s['mip0']=='reduced':
            raise ValueError('Conflicting mip0 detail requests')
        if out.is_relative_to(pathlib.Path(a.base).resolve().parent):
            raise ValueError('Material detail requires staging outside the game folder')
    ads_scales=None
    if getattr(a,'experimental_ads',False):
        # Opt-in staging only, not a native receiver or a qualification.
        # Keep camera changes separate from any temporal launch at first.
        if s['upscaler']!='native':
            raise ValueError('Experimental ADS requires separate native validation')
        if names or vehicle_levels or s['viewmodel_fov']!='preserve' or s['weapons']=='on' or s['improved_graphics']=='on':
            raise ValueError('Experimental ADS requires stock weapon resources and no other FOV package')
        if out.is_relative_to(pathlib.Path(a.base).resolve().parent):
            raise ValueError('Experimental ADS requires staging outside the game folder')
        ads_scales=(getattr(a,'ads_scene_pct',100),getattr(a,'ads_weapon_pct',100),
                    s['ads_scale_pct'] if s['ads_mode']=='custom' else 100)
        if ads_scales==(100,100,100):
            raise ValueError('No experimental ADS changes requested')
    elif getattr(a,'ads_scene_pct',100)!=100 or getattr(a,'ads_weapon_pct',100)!=100:
        raise ValueError('ADS angle options require --experimental-ads')
    overlap=cross_archive_overlap(s,names)
    dof=p['dof_profile_merge']['requested'];merge=dof and s['improved_graphics']=='on';stock=dof and not merge
    blockers=overlap['blocking_candidates']
    if merge:
        # Consume exactly one source-pinned collision; all other collisions fail.
        expected={'package':b.DOF_PACKAGE,'key':b.DOF_PROFILE_KEY,'mapping':'hex_filename_candidate',
                  'native_source':'graphics','package_sha256':b.DOF_RESOURCE_SHA,'native_sha256':b.DOF_GRAPHICS_SHA}
        matches=[m for m in blockers if all(m.get(k)==v for k,v in expected.items())]
        if len(matches)!=1:raise ValueError('DOF merge evidence mismatch')
        blockers=[m for m in blockers if m is not matches[0]]
    if blockers:
        details='; '.join(f"{m['package']} / {m['native_source']} / {m['key']}" for m in blockers)
        raise ValueError('Unresolved cross-archive resource overlap: '+details+
                         '; resolve the resource merge before combining these options')
    out.parent.mkdir(parents=True,exist_ok=True);tmp=pathlib.Path(tempfile.mkdtemp(prefix='.fc4-native-',dir=out.parent))
    try:
        report={'cross_archive_overlap':overlap,'warning':'Manifest correlation only; unmapped/indirect resources, engine precedence and functional conflicts remain unverified. No installation performed.'}
        consumed={};target_map=None
        if names:
            dest=tmp/'packages';dest.mkdir()
            if names:
                consume=tuple(name for name in (b.DOF_PACKAGE,view.PACKAGE) if name in names)
                opts={'consume':consume} if consume else {}
                if stock or s['viewmodel_fov']!='preserve':opts['consumed']=consumed
                report['golden_count']=selected_golden(pathlib.Path(a.golden),names,dest,**opts)
            if dof:
                if merge:
                    report['cross_archive_overlap']['resolved_in_staging_only']=matches
                    report['cross_archive_overlap']['blocking_candidates']=blockers
                report['dof_package_consumed']=b.DOF_PACKAGE
                report['dof_merge_note']='Only both DOF fields across five levels; veryhigh corrected beyond the original package. Other source profile bytes preserved. Game effect and archive precedence unverified.'
        if s['viewmodel_fov']!='preserve':
            target_map=(view.targets(consumed[view.PACKAGE],int(s['viewmodel_fov']),key_module.name_key)
                        if view.PACKAGE in consumed else view.pinned_targets(int(s['viewmodel_fov'])))
            selected=['base']+[name for name,option in (('graphics','improved_graphics'),('weapons','weapons')) if s[option]=='on']
            conflicts=view.native_overlaps(target_map,b.M,selected)
            if len(target_map)!=240 or conflicts['base'] or conflicts.get('graphics') or len(conflicts.get('weapons',[]))!=(60 if s['weapons']=='on' else 0):
                raise ValueError('Unresolved Viewmodel FOV archive overlap or target coverage')
            # Reject indirect edits by other packages and any direct target
            # paths, even when not present in a selected native manifest.
            if any(x['package']!=view.PACKAGE for x in overlap['indirect_metadata']):
                raise ValueError('Additional package has unresolved indirect edits with Viewmodel')
            for name in names:
                if name==view.PACKAGE:continue
                pkg=next(x for x in b.G['packages'] if x['name']==name)
                for item in pkg['files']:
                    path=item['path'].replace('\\','/')
                    if path.casefold().startswith('info') or path.casefold().endswith(('.jpg','.jpeg','.png')):continue
                    keys=set()
                    try:keys.add(key_module.name_key(path))
                    except UnicodeEncodeError:pass
                    match=re.match(r'^([0-9a-fA-F]{16})\.',path.rsplit('/',1)[-1])
                    if match:keys.add(match.group(1).lower())
                    if keys&target_map.keys():raise ValueError('Additional package overlaps Viewmodel: '+name)
            report['viewmodel']={'package':view.PACKAGE,'option_id':'WpnFOV','requested_value':s['viewmodel_fov'],'applied':False,'targets':len(target_map),'native_overlaps':conflicts,'package_consumed':view.PACKAGE in consumed,'target_map_sha256':view.TARGET_MAP_SHA,'golden_required_for_viewmodel':False,'game_effect_verified':False}
        native_opts={'merge_dof':True} if merge else ({'stock_dof':b.restore_stock_dof_profile(consumed[b.DOF_PACKAGE])} if stock else {})
        if target_map is not None:native_opts['viewmodel_targets']=target_map
        if vehicle_levels:native_opts['vehicle_levels']=vehicle_levels
        if sharper_sights:native_opts['sharper_sights']=sharper_sights
        if detail_mip0:native_opts['detail_mip0']=True
        if terrain_detail:native_opts['terrain_detail']=True
        if ads_scales is not None:native_opts['ads_scales']=ads_scales
        if s['blood']=='on':
            native_opts['blood_resource']=b.read_blood_resource(a.blood)
            report['blood_package_consumed']=b.BLOOD_PACKAGE
        report['native']=b.native(a.base,a.graphics if s['improved_graphics']=='on' else None,a.weapons if s['weapons']=='on' else None,tmp/'native',**native_opts)
        if target_map is not None:
            report['viewmodel']['staged']=report['native']['viewmodel']['staged']
        (tmp/'report.json').write_text(json.dumps(report,indent=2));tmp.rename(out);return report
    except BaseException:shutil.rmtree(tmp,ignore_errors=True);raise
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--settings',required=True);p.add_argument('--base',required=True);p.add_argument('--output',required=True)
    for k in ('graphics','weapons','blood','golden'):p.add_argument('--'+k)
    p.add_argument('--vehicle-fov',type=int,choices=range(75,121,5))
    p.add_argument('--mount-fov',type=int,choices=range(75,121,5))
    p.add_argument('--sharper-sights',help='Experimental local pinned Golden Path .zip/.bin or Sharper Vanilla Sights .a3; no installation')
    p.add_argument('--detail-mip0',action='store_true',help='Experimental stock Ultra texture mip0 loading')
    p.add_argument('--terrain-detail',action='store_true',help='Experimental stock Ultra terrain detail distance 400; native request only')
    p.add_argument('--experimental-ads',action='store_true',help='Stage eligible authenticated stock ADS records, report all refusals; native request only')
    p.add_argument('--ads-scene-pct',type=int,choices=range(75,126,5),default=100)
    p.add_argument('--ads-weapon-pct',type=int,choices=range(75,126,5),default=100)
    a=p.parse_args();print(json.dumps(rebuild(parse(pathlib.Path(a.settings).read_text()),a),indent=2))
