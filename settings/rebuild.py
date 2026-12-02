"""Build selected native resources into a NEW staging folder; never install."""
import argparse, hashlib, importlib.util, json, pathlib, shutil, tempfile, sys
from stage import parse,plan,ROOT
spec=importlib.util.spec_from_file_location('native_builder',ROOT/'native-builder/build.py')
b=importlib.util.module_from_spec(spec);spec.loader.exec_module(b)
def selected_golden(src,names,out):
    b.require(src,b.M['golden']); lookup={p['name']:p for p in b.G['packages']}; paths={}; count=0
    with src.open('rb') as f:
        for name in names:
            p=lookup[name]
            if not p['eligible'] or pathlib.Path(name).name!=name: raise ValueError('unapproved package')
            for item in p['files']:
                k=item['path'].casefold()
                if k.startswith('info') or k.endswith(('.jpg','.jpeg','.png')):continue
                if k in paths and paths[k]!=item['sha256']:raise ValueError('direct path conflict: '+k)
                paths[k]=item['sha256']
            f.seek(p['offset']);data=f.read(p['size'])
            if hashlib.sha256(data).hexdigest()!=p['sha256']:raise ValueError('package hash mismatch')
            (out/name).write_bytes(data);count+=1
    return count

def rebuild(s,a):
    p=plan(s);out=pathlib.Path(a.output).resolve()
    if out.exists():raise FileExistsError(out)
    for key in ('graphics','weapons','blood'):
        enabled='--'+key in p['native_builder_flags']
        if enabled and not getattr(a,key):raise ValueError('Missing input: '+key)
    if (p['golden_packages'] or s['viewmodel_fov']!='preserve') and not a.golden:raise ValueError('Missing Golden Path container')
    out.parent.mkdir(parents=True,exist_ok=True);tmp=pathlib.Path(tempfile.mkdtemp(prefix='.fc4-native-',dir=out.parent))
    try:
        report={'native':b.native(a.base,a.graphics if s['improved_graphics']=='on' else None,a.weapons if s['weapons']=='on' else None,tmp/'native'),'warning':'Cross-archive compatibility and functional conflicts not validated; no installation performed.'}
        if p['golden_packages'] or s['blood']=='on' or s['viewmodel_fov']!='preserve':
            dest=tmp/'packages';dest.mkdir()
            if p['golden_packages']:report['golden_count']=selected_golden(pathlib.Path(a.golden),p['golden_packages'],dest)
            if s['viewmodel_fov']!='preserve':
                selected_golden(pathlib.Path(a.golden),['Selectable Viewmodel FOV.a3'],dest)
                report['viewmodel']={'package':'Selectable Viewmodel FOV.a3','option_id':'WpnFOV','requested_value':s['viewmodel_fov'],'applied':False,'instruction':'Select this option in a compatible Mod Installer. Check conflicts with weapon archive modifications first.'}
            if s['blood']=='on':
                blood=pathlib.Path(a.blood);b.require(blood,b.M['blood']);shutil.copyfile(blood,dest/'FC4 Blood Size Splatter.a3')
        (tmp/'report.json').write_text(json.dumps(report,indent=2));tmp.rename(out);return report
    except BaseException:shutil.rmtree(tmp,ignore_errors=True);raise
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--settings',required=True);p.add_argument('--base',required=True);p.add_argument('--output',required=True)
    for k in ('graphics','weapons','blood','golden'):p.add_argument('--'+k)
    a=p.parse_args();print(json.dumps(rebuild(parse(pathlib.Path(a.settings).read_text()),a),indent=2))
