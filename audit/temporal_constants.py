"""Extract reflection metadata for exact temporal shader signatures, never bytecode."""
import argparse, hashlib, json, pathlib, runpy, struct
ROOT=pathlib.Path(__file__).resolve().parents[1]
def extract(fat):
    base=runpy.run_path(str(ROOT/'audit/scan_patch.py')); evidence=json.loads((ROOT/'audit/native-pipeline-evidence.json').read_text())
    target={(s['key'],s['sha256']) for s in evidence['candidates'] if ('temporal_scene' in s['labels'] or (s['key'],s['sha256'])==('bc2fe2af8d2a1d24','91ae2cd5bba4515b3f24525ae046e20b6361213012783f4c10f3c593880bfb20')) and any(b['name']=='CTemporalEffectsProvider' for b in s['bindings'])}; keys={k for k,h in target}
    data=fat.read_bytes(); dat=fat.with_suffix('.dat'); size=dat.stat().st_size
    sig,ver,platform,subentries,subs,n=struct.unpack_from('<6I',data)
    if (sig,ver,subentries,subs)!=(0x46415432,9,0,0) or len(data)!=32+20*n or data[-8:]!=bytes(8):raise ValueError('invalid FAT')
    result=[]
    with dat.open('rb') as f:
        for a,h,x,o,z in struct.iter_unpack('<5I',data[24:-8]):
            key=f'{a:08x}{h:08x}'
            if key not in keys:continue
            off=(o<<2)|(z>>30); length=z&0x3fffffff
            if off+length>size or length>16*1024**2 or x>>2>16*1024**2 or x&3 not in (0,1):raise ValueError('invalid entry')
            f.seek(off);d=f.read(length);d=base['decompress'](d,x>>2) if x&3 else d
            for sh in base['shader_inspect'](d):
                if (key,sh['sha256']) not in target:continue
                start=int(sh['file_offset'],16);blob=d[start:start+sh['size']]
                for i in range(struct.unpack_from('<I',blob,28)[0]):
                    co=struct.unpack_from('<I',blob,32+4*i)[0]
                    if blob[co:co+4]!=b'RDEF':continue
                    c=blob[co+8:co+8+struct.unpack_from('<I',blob,co+4)[0]]
                    cb,table,_,_,version=struct.unpack_from('<5I',c)
                    if version!=0xffff0500 or cb>64 or table+24*cb>len(c):raise ValueError('unsupported RDEF')
                    def name(offset):
                        if not 0<=offset<len(c) or b'\0' not in c[offset:]:raise ValueError('invalid name')
                        return c[offset:].split(b'\0',1)[0].decode('ascii')
                    for j in range(cb):
                        no,vc,vt,bs,flags,typ=struct.unpack_from('<6I',c,table+24*j)
                        if name(no)!='CTemporalEffectsProvider':continue
                        if vc>64 or vt+40*vc>len(c):raise ValueError('invalid variables')
                        variables=[]
                        for l in range(vc):
                            vn,vo,vs=struct.unpack_from('<3I',c,vt+40*l)
                            if vo+vs>bs:raise ValueError('variable range')
                            variables.append({'name':name(vn),'offset':vo,'size':vs})
                        result.append({'key':key,'sha256':sh['sha256'],'buffer':'CTemporalEffectsProvider','size':bs,'variables':variables})
    if {(r['key'],r['sha256']) for r in result}!=target or len(result)!=len(target):raise ValueError('missing/duplicate shader layout')
    return sorted(result,key=lambda r:r['sha256'])
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('fat',type=pathlib.Path);a=p.parse_args();print(json.dumps(extract(a.fat),indent=2))
