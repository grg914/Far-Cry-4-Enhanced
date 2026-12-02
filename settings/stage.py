"""Offline staging only. No game writes, native installer execution or network."""
import argparse, json, pathlib, shutil, tempfile, xml.etree.ElementTree as ET, re, hashlib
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
    if result['hdr']!='off' and result['natural']=='on': raise ValueError('SDR FC4Natural incompatible with native HDR request')
    return result

def settings_text(s): return ''.join(f'{k}={v}\n' for k,v in s.items())

def plan(s):
    return {'requested':s,'runtime_effective':{'upscaler':'native','hdr':'off'},
        'pending_engine_binding': [k for k in ('upscaler','hdr') if s[k] not in ('off','native')],
        'native_builder_flags': [v for k,v in [('improved_graphics','--graphics'),('weapons','--weapons'),('blood','--blood')] if s[k]=='on'],
        'golden_packages':[v for k,v in [('e3_lighting','E3 2014 Lighting.a3'),('vibrant_water','vibrantwater.a3')] if s[k]=='on'],
        'notes':'Archive modules require rebuild, conflict validation and restart. No automatic installation. DLSS/HDR remain disabled.'}

def stage(s,profile,out):
    out=pathlib.Path(out).resolve()
    if out.exists(): raise FileExistsError(out)
    raw=pathlib.Path(profile).read_bytes()
    if len(raw)>2_000_000 or b'<!' in raw or b'\x00' in raw: raise ValueError('unsupported profile')
    tree=ET.fromstring(raw); r=tree.find('RenderProfile'); q=tree.find('RenderProfile/CustomQuality/quality')
    if tree.tag!='GamerProfile' or r is None or q is None: raise ValueError('unknown profile structure')
    if s['texture']=='ultrahigh': r.set('Quality','custom'); q.set('TextureQuality','ultrahigh')
    if s['mip0']=='full': r.set('DisableLoadingMip0','0')
    out.parent.mkdir(parents=True,exist_ok=True); tmp=pathlib.Path(tempfile.mkdtemp(prefix='.fc4-stage-',dir=out.parent))
    try:
        (tmp/'GamerProfile.xml').write_bytes(ET.tostring(tree,encoding='utf-8'))
        (tmp/'Enhanced.cfg').write_text(settings_text(s),encoding='ascii')
        (tmp/'plan.json').write_text(json.dumps(plan(s),indent=2),encoding='utf-8')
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
