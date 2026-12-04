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
    if consume not in (set(),{b.DOF_PACKAGE}) or not consume.issubset(names):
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
                if digest!=b.DOF_PACKAGE_SHA:raise ValueError('DOF package source hash mismatch')
                if consumed is not None:consumed[name]=data
                continue # Its intended DOF fields are merged into the single native profile.
            with (out/name).open('xb') as dest:dest.write(data)
            count+=1
    return count
def rebuild(s,a):
    p=plan(s);out=pathlib.Path(a.output).resolve()
    if out.exists():raise FileExistsError(out)
    for key in ('graphics','weapons','blood'):
        enabled='--'+key in p['native_builder_flags']
        if enabled and not getattr(a,key):raise ValueError('Missing input: '+key)
    if (p['golden_packages'] or s['viewmodel_fov']!='preserve') and not a.golden:raise ValueError('Missing Golden Path container')
    names=list(p['golden_packages'])
    if s['viewmodel_fov']!='preserve':names.append(view.PACKAGE)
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
        consumed={};inspected={}
        if p['golden_packages'] or s['viewmodel_fov']!='preserve':
            dest=tmp/'packages';dest.mkdir()
            if names:
                opts={'consume':(b.DOF_PACKAGE,)} if dof else {}
                if stock:opts['consumed']=consumed
                if s['viewmodel_fov']!='preserve':opts['inspected']=inspected
                report['golden_count']=selected_golden(pathlib.Path(a.golden),names,dest,**opts)
            if dof:
                if merge:
                    report['cross_archive_overlap']['resolved_in_staging_only']=matches
                    report['cross_archive_overlap']['blocking_candidates']=blockers
                report['dof_package_consumed']=b.DOF_PACKAGE
                report['dof_merge_note']='Only both DOF fields across five levels; veryhigh corrected beyond the original package. Other source profile bytes preserved. Game effect and archive precedence unverified.'
            if s['viewmodel_fov']!='preserve':
                target_map=view.targets(inspected[view.PACKAGE],int(s['viewmodel_fov']),key_module.name_key)
                selected=['base']+[name for name,option in (('graphics','improved_graphics'),('weapons','weapons')) if s[option]=='on']
                conflicts=view.native_overlaps(target_map,b.M,selected)
                if any(conflicts.values()):
                    counts=', '.join(f'{name}: {len(keys)}' for name,keys in conflicts.items() if keys)
                    raise ValueError('Unresolved Viewmodel FOV archive overlap ('+counts+'); full selective FCB merge required')
                report['viewmodel']={'package':view.PACKAGE,'option_id':'WpnFOV','requested_value':s['viewmodel_fov'],'applied':False,'targets':len(target_map),'native_overlaps':conflicts,'instruction':'External Mod Installer candidate only; full resource coverage and engine effect not verified.'}
        native_opts={'merge_dof':True} if merge else ({'stock_dof':b.restore_stock_dof_profile(consumed[b.DOF_PACKAGE])} if stock else {})
        if s['blood']=='on':
            native_opts['blood_resource']=b.read_blood_resource(a.blood)
            report['blood_package_consumed']=b.BLOOD_PACKAGE
        report['native']=b.native(a.base,a.graphics if s['improved_graphics']=='on' else None,a.weapons if s['weapons']=='on' else None,tmp/'native',**native_opts)
        (tmp/'report.json').write_text(json.dumps(report,indent=2));tmp.rename(out);return report
    except BaseException:shutil.rmtree(tmp,ignore_errors=True);raise
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--settings',required=True);p.add_argument('--base',required=True);p.add_argument('--output',required=True)
    for k in ('graphics','weapons','blood','golden'):p.add_argument('--'+k)
    a=p.parse_args();print(json.dumps(rebuild(parse(pathlib.Path(a.settings).read_text()),a),indent=2))
