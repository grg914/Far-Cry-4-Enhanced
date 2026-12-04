"""Read-only stock FCB validation. Report hashes/field values, never payloads."""
import argparse,hashlib,importlib.util,json,pathlib,struct
ROOT=pathlib.Path(__file__).resolve().parent.parent
spec=importlib.util.spec_from_file_location('fc4_viewmodel',ROOT/'native-builder/viewmodel.py')
view=importlib.util.module_from_spec(spec);spec.loader.exec_module(view)
def digest(raw):return hashlib.sha256(raw).hexdigest()

def source_evidence():
    return json.loads((ROOT/'audit/module-overlap-evidence.json').read_text(encoding='utf-8'))['viewmodel_source_validation']['installed_archive_location']['multicommon']

def read_index(raw,evidence):
    if digest(raw)!=evidence['sha256']:raise ValueError('multicommon FAT SHA-256 mismatch')
    if len(raw)<32:raise ValueError('FAT header')
    sig,version,platform,subentries,subs,n=struct.unpack_from('<6I',raw)
    if (sig,version,platform,subentries,subs,n)!=(0x46415432,9,evidence['platform'],0,0,evidence['entries']) or len(raw)!=32+20*n or raw[-8:]!=bytes(8):
        raise ValueError('FAT structure mismatch')
    records=evidence['records'];found={}
    for a,b,flags,o,z in struct.iter_unpack('<5I',raw[24:-8]):
        key=f'{a:08x}{b:08x}'
        if key not in records:continue
        row=[flags,(o<<2)|(z>>30),z&0x3fffffff]
        if key in found or row!=records[key]:raise ValueError('FAT target metadata mismatch '+key)
        found[key]=row
    if found!=records:raise ValueError('FAT target coverage mismatch')
    return found

def read_record(f,record):
    flags,offset,size=record
    if flags&3!=1 or not 0<size<=16*1024*1024:raise ValueError('unsupported resource compression')
    f.seek(offset);stored=f.read(size)
    if len(stored)!=size:raise ValueError('DAT record truncated')
    return stored,view.lzo1x_decode(stored,flags>>2)

def probe(data_dir):
    root=pathlib.Path(data_dir).resolve()
    evidence=source_evidence()
    fat=root/evidence['archive'];dat=fat.with_suffix('.dat')
    for p in (fat,dat):
        if not p.is_file() or not p.resolve().is_relative_to(root):raise ValueError('missing or external source archive')
    with fat.open('rb') as f:raw=f.read(128*1024*1024+1)
    records=read_index(raw,evidence)
    rows={};errors={}
    with dat.open('rb') as f:
        for key,record in sorted(records.items()):
            try:
                stored,original=read_record(f,record)
                nodes,fields,links=view.fcb_layout(original)
                vals={}
                for i,(a,b) in enumerate(view.PAIRS):
                    matches=[x for x in fields if (x[1],x[2])==(a,b)]
                    if len(matches)!=1 or matches[0][4]!=4:raise ValueError('nonunique FOV field')
                    vals[view.NAMES[i][1]]=struct.unpack_from('<f',original,matches[0][3])[0]
                outputs={}
                for level in view.LEVELS:
                    edited=view.edit_fcb(original,level,level)
                    outputs[str(level)]=digest(edited)
                rows[key]={'stored_sha256':digest(stored),'decoded_sha256':digest(original),'decoded_bytes':len(original),'node_count':len(nodes),'field_count':len(fields),'object_reference_count':len(links),'original_fov':vals,'edited_sha256':outputs}
            except (ValueError,struct.error,OSError) as e:errors[key]=str(e)
    return {'schema':1,'source_fat_sha256':digest(raw),'targets':len(records),'verified':len(rows),'edit_trials':sum(len(x['edited_sha256']) for x in rows.values()),'resources':rows,'errors':errors,'all_verified':len(rows)==len(records) and not errors,'game_writes':False,'game_effect_verified':False,'archive_precedence_verified':False}

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--data-dir',required=True);p.add_argument('--output',required=True)
    a=p.parse_args();out=pathlib.Path(a.output).resolve()
    if out.is_relative_to(pathlib.Path(a.data_dir).resolve()):raise ValueError('output must be outside game data')
    report=probe(a.data_dir)
    with out.open('x',encoding='utf-8') as f:json.dump(report,f,indent=2,allow_nan=False);f.write('\n')
    print(f"Verified {report['verified']}/{report['targets']}, {report['edit_trials']} edits. {out}")
    raise SystemExit(0 if report['all_verified'] else 1)
