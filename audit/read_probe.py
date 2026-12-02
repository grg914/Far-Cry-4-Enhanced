"""Annotate v0.1 TXAA probe logs; never authorizes DLSS or runs the game."""
import argparse, json, pathlib, re

def parse(text, report):
    modes={v['mode']:v for v in report['shader_variants']};out=[];row=None
    for line in text.splitlines():
        m=re.fullmatch(r'call=(\d+) mode=(\d+) viewport_candidate=([^,]+),(.+)',line)
        if m:
            row={'call':int(m[1]),'mode':int(m[2]),'views':{}};out.append(row);continue
        if row is None:continue
        m=re.fullmatch(r'\s*(target|ps[012]) present=(\d+) size=(\d+)x(\d+) format=(\d+) viewFormat=(\d+) viewDimension=(\d+) samples=(\d+) mips=(\d+) array=(\d+) bind=0x([0-9A-Fa-f]+)',line)
        if m:row['views'][m[1]]=dict(zip(('present','width','height','format','view_format','view_dimension','samples','mips','array'),map(int,m.groups()[1:10])),bind=int(m[11],16))
    for r in out:
        mode=modes.get(r['mode']);r['dlss_activation_allowed']=False
        if not mode:r['status']='unknown_mode';continue
        r['slot1_candidate']=mode['slot1_candidate'];r['slot2_reprojected_candidate']=mode['slot2_reprojected_candidate'];r['difference_diagnostic_candidate']=mode['glsl_difference_visualization']
        expected={'target':1};
        if mode['msaa']:expected['ps0']=mode['msaa']
        if mode['slot1_candidate']!='unused':expected['ps1']=1
        if mode['slot2_reprojected_candidate']:expected['ps2']=1
        errors=[]
        for key,samples in expected.items():
            v=r['views'].get(key)
            if not v or not v['present'] or not v['width'] or not v['height'] or v['samples']!=samples:errors.append(key)
        if 'ps0' in expected and not errors:
            a,b=r['views']['ps0'],r['views']['target']
            if (a['width'],a['height'])!=(b['width'],b['height']):errors.append('ps0/target size')
        r['status']='incompatible_or_missing' if errors else 'candidate_metadata_matches';r['issues']=errors
    return {'samples':out,'dlss_activation_allowed':False,'warning':'The probe log itself does not prove the DLL hash or the role/encoding of actual game resources. Match original SHA256 separately.'}

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('log',type=pathlib.Path);a=p.parse_args()
    if a.log.stat().st_size>1024*1024:raise ValueError('Log exceeds 1 MiB')
    report=json.loads(pathlib.Path(__file__).with_name('txaa-modes.json').read_text())
    print(json.dumps(parse(a.log.read_text(encoding='utf-8',errors='replace'),report),indent=2))
