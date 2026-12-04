"""Locate unresolved Viewmodel targets in private installed FAT indexes.
Read-only game access; output JSON metadata only. No DAT payload extraction.
"""
import argparse, hashlib, json, pathlib, struct
ROOT=pathlib.Path(__file__).resolve().parent.parent

def target_keys():
    e=json.loads((ROOT/'audit/module-overlap-evidence.json').read_text(encoding='utf-8'))['viewmodel_source_validation']
    keys=e['unlocated_combined_keys']+e['weapons_only_keys']
    if len(keys)!=46 or len(set(keys))!=46 or any(len(k)!=16 or any(c not in '0123456789abcdef' for c in k) for k in keys):
        raise ValueError('invalid saved Viewmodel key set')
    return set(keys)

def scan(root,keys):
    root=pathlib.Path(root).resolve()
    if not root.is_dir():raise ValueError('data directory does not exist')
    candidates=sorted(root.rglob('*.fat'))
    if not candidates:raise ValueError('no FAT indexes found')
    hits={k:[] for k in sorted(keys)};archives=[];errors=[]
    for p in candidates:
        relative=p.relative_to(root).as_posix()
        try:
            if p.is_symlink() or not p.resolve().is_relative_to(root):raise ValueError('external/symlink index')
            size=p.stat().st_size
            if not 32<=size<=128*1024*1024:raise ValueError('index size outside supported range')
            with p.open('rb') as f:raw=f.read(size+1)
            if len(raw)!=size:raise ValueError('index size changed')
            sig,version,platform,subentries,subs,n=struct.unpack_from('<6I',raw)
            if (sig,version,subentries,subs)!=(0x46415432,9,0,0) or len(raw)!=32+20*n or raw[-8:]!=bytes(8):
                raise ValueError('unsupported FAT layout')
            seen=set();local={}
            for a,h,flags,o,z in struct.iter_unpack('<5I',raw[24:-8]):
                k=f'{a:08x}{h:08x}'
                if k in seen:raise ValueError('duplicate FAT key')
                seen.add(k)
                if k in hits:
                    local[k]={'archive':relative,'flags':flags,'offset':(o<<2)|(z>>30),'stored_bytes':z&0x3fffffff}
            archives.append({'archive':relative,'sha256':hashlib.sha256(raw).hexdigest(),'entries':n,'platform':platform})
            for k,row in local.items():hits[k].append(row)
        except (OSError,ValueError,struct.error) as exc:errors.append({'archive':relative,'error':str(exc)})
    return {'schema':1,'targets':len(keys),'archives':archives,'errors':errors,'matches':{k:v for k,v in hits.items() if v},'not_found':[k for k,v in hits.items() if not v],'complete_supported_index_scan':not errors,'engine_precedence_verified':False,'payload_read':False}

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--data-dir',required=True);p.add_argument('--output',required=True)
    a=p.parse_args();report=scan(a.data_dir,target_keys());out=pathlib.Path(a.output).resolve()
    if out.is_relative_to(pathlib.Path(a.data_dir).resolve()):raise ValueError('report must be outside game data directory')
    with out.open('x',encoding='utf-8') as f:json.dump(report,f,indent=2);f.write('\n')
    print(f"Matched {len(report['matches'])}/{report['targets']} targets; {len(report['errors'])} unsupported indexes. {out}")
