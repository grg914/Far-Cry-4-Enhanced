"""Read-only native shader and profile evidence. Never executes or copies game code."""
import argparse, collections, hashlib, json, pathlib, re, struct, runpy
from xml.etree import ElementTree as ET
HERE=pathlib.Path(__file__).resolve().parent
base=runpy.run_path(str(HERE/'scan_patch.py'))

MOTION={'MotionVectorsTexture','MotionVectorsTexture_TextureObject','MotionVectorTexture','MotionVectorSampler'}
HDR={'CPostFxHDRPostEffectsParameterProvider','CPostFxHDRBloomEffectsParameterProvider','LuminanceSampler'}
DEPTH={'DepthTexture','DepthTexture_TextureObject','LinearDepthTexture','LinearDepthTexture__TexObj__','HalfLinearDepthTexture'}

def classify(names):
    labels=[]
    if names & MOTION and 'SceneColorPreviousFrameTexture' in names and 'SceneColorTexture' in names: labels.append('temporal_scene')
    if names & MOTION: labels.append('motion_candidate')
    if names & DEPTH: labels.append('depth_candidate')
    if names & HDR: labels.append('hdr_candidate')
    if 'CSMAAParameterProvider' in names: labels.append('smaa_candidate')
    return labels

def profiles(fat):
    data=fat.read_bytes(); dat=fat.with_suffix('.dat'); out=[]
    if len(data)<32 or len(data)!=32+20*struct.unpack_from('<I',data,20)[0]: raise ValueError('FAT size')
    with dat.open('rb') as f:
        for a,h,x,o,z in struct.iter_unpack('<5I',data[24:-8]):
            off=(o<<2)|(z>>30); n=z&0x3fffffff
            if n>128*1024**2 or x>>2>128*1024**2 or off+n>dat.stat().st_size or x&3 not in (0,1): raise ValueError('FAT bounds')
            f.seek(off); d=f.read(n)
            if x&3:d=base['decompress'](d,x>>2)
            if not d.lstrip(b'\xef\xbb\xbf \t\r\n').startswith(b'<Profile'):continue
            try: root=ET.fromstring(d)
            except ET.ParseError:continue
            if root.tag!='Profile':continue
            flags={k:v for k,v in root.attrib.items() if re.search(r'subresolution|mip0|^quality$|^resolution[xy]$',k,re.I)}
            out.append({'key':f'{a:08x}{h:08x}','sha256':hashlib.sha256(d).hexdigest(),'root_flags':flags,'quality_ids':[e.attrib['id'] for e in root.iter('quality') if 'id' in e.attrib], 'has_render_quality':root.find('RenderQuality') is not None})
    return out

def summarize(scans, common):
    shader_scan=next(s for s in scans if s['archive']=='shadersobj.fat'); stages=collections.Counter(); counts=collections.Counter(); candidates=[]; bindings=collections.Counter()
    for resource in shader_scan['shader_resources']:
        for s in resource['shaders']:
            names={b['name'] for b in s['bindings']}; stages[s['stage']]+=1; bindings.update(names); labels=classify(names); counts.update(labels)
            if labels: candidates.append({'key':resource['key'],'sha256':s['sha256'],'stage':s['stage'],'labels':labels,'bindings':s['bindings']})
    return {'archives':[{k:s[k] for k in ('archive','stats','errors')} for s in scans], 'stages':dict(stages),'candidate_counts':dict(counts),'profiles':profiles(common),'binding_counts':{k:v for k,v in bindings.items() if k in MOTION|HDR|DEPTH or k.startswith(('SceneColor','CTemporal','MotionVectorsHistory','CSMAA'))},'candidates':candidates,'activation_allowed':False,'limitations':['Shader reflection names are not proof of runtime usage or semantics.','Subresolution settings are observed in an Xbox/Durango profile, not validated on PC.','No native menu binding, HDR output, or DLSS evaluation is implemented by this scanner.']}

def main():
    p=argparse.ArgumentParser();p.add_argument('directory',type=pathlib.Path);p.add_argument('--existing-scan',type=pathlib.Path,help='Optional local JSON from scan_patch.py');a=p.parse_args(); common=a.directory/'common.fat'; shaders=a.directory/'shadersobj.fat'
    scans=json.loads(a.existing_scan.read_text()) if a.existing_scan else [base['scan'](x) for x in (common,shaders)]
    print(json.dumps(summarize(scans,common),indent=2))
if __name__=='__main__':main()
