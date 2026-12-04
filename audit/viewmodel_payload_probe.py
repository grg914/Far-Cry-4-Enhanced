"""Read-only stock FCB validation. Report hashes/field values, never payloads."""
import argparse,hashlib,importlib.util,json,math,pathlib,runpy,struct
from collections import Counter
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

def baseline_group(payloads,desired,pairs):
    """Aggregate original values versus the exact requested trial, not camera output."""
    if not desired or set(payloads)!=set(desired):raise ValueError('Baseline target coverage mismatch')
    rows=[];changed_resources=set()
    for pair in pairs:
        originals=Counter();deltas=Counter();same=up=down=0
        for key,raw in payloads.items():
            found=[x for x in view.fcb_layout(raw)[1] if (x[1],x[2])==pair]
            if len(found)!=1 or found[0][4]!=4 or found[0][5]:
                raise ValueError('Ambiguous baseline FOV field')
            old=struct.unpack_from('<f',raw,found[0][3])[0]
            if not math.isfinite(old) or not 0<old<180:raise ValueError('Invalid baseline FOV')
            requested=desired[key][pair]
            delta=requested-old
            originals[old]+=1;deltas[delta]+=1
            if delta==0:same+=1
            else:
                changed_resources.add(key)
                up+=int(delta>0);down+=int(delta<0)
        rows.append({'object_hash':f'{pair[0]:08x}','field_hash':f'{pair[1]:08x}',
                     'unchanged':same,'increased':up,'decreased':down,
                     'original_histogram':dict(sorted(originals.items())),
                     'requested_minus_original_histogram':dict(sorted(deltas.items()))})
    return {'resources':len(payloads),'resources_with_any_change':len(changed_resources),'fields':rows}

def combined_baseline(data_dir):
    """Authenticate all original targets using existing readers; no rebuild or writes."""
    root=pathlib.Path(data_dir).resolve()
    vehicle=runpy.run_path(str(ROOT/'native-builder/vehicle_fov.py'))
    targets=view.pinned_targets(95)
    stock,_=view.read_stock_targets(root,targets)
    levels=vehicle['selected'](120,120)
    vehicle_stock=vehicle['read_sources'](root,levels,vars(view))
    groups={'viewmodel':baseline_group(stock,{k:dict(zip(view.PAIRS,v)) for k,v in targets.items()},view.PAIRS)}
    for kind,level in levels.items():
        keys=vehicle['KEYS'][kind]
        groups[kind]=baseline_group({k:vehicle_stock[k] for k in keys},
                                   {k:dict.fromkeys(vehicle['PAIRS'],level) for k in keys},vehicle['PAIRS'])
    return {'schema':1,'scope':'Original field values versus pinned 95/120/120 trial; not effective camera angles',
            'groups':groups,'game_writes':False,'rebuild_performed':False,
            'archive_precedence_verified':False,'game_effect_verified':False,'all_verified':True}

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--data-dir',required=True);p.add_argument('--output',required=True)
    p.add_argument('--combined-baseline',action='store_true',help='Compare all 345 authenticated stock FOV targets to pinned trial; no rebuild')
    a=p.parse_args();out=pathlib.Path(a.output).resolve()
    if out.exists() or out.is_relative_to(pathlib.Path(a.data_dir).resolve().parent):raise ValueError('output must be new and outside game folder')
    report=combined_baseline(a.data_dir) if a.combined_baseline else probe(a.data_dir)
    with out.open('x',encoding='utf-8') as f:json.dump(report,f,indent=2,allow_nan=False);f.write('\n')
    if a.combined_baseline:
        for kind,group in report['groups'].items():
            print(f"{kind}: {group['resources_with_any_change']}/{group['resources']} resources differ from stock")
        print(out)
    else:print(f"Verified {report['verified']}/{report['targets']}, {report['edit_trials']} edits. {out}")
    raise SystemExit(0 if report['all_verified'] else 1)
