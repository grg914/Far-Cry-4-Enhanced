"""End-to-end local Viewmodel reconstruction. No game writes, no payload export.
Builds a temporary archive outside the game, independently verifies all keys,
payload hashes and both FOV fields, then removes the temporary archive.
"""
import argparse,contextlib,hashlib,json,pathlib,runpy,struct,subprocess,sys,tempfile,traceback
from types import SimpleNamespace
ROOT=pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0,str(ROOT/'settings'))
import rebuild
vehicle=runpy.run_path(str(ROOT/'native-builder/vehicle_fov.py'))

def verify_non_fov(key,raw,flags,source_file,source_record,expected_sha256):
    """Check both stored identity and the manifest's decoded payload digest."""
    source_flags,source_offset,source_size=source_record
    if (flags,len(raw))!=(source_flags,source_size):
        raise ValueError('Non-FOV record metadata mismatch '+key)
    source_file.seek(source_offset)
    if source_file.read(source_size)!=raw:
        raise ValueError('Non-FOV stored payload mismatch '+key)
    compression=flags&3
    if compression==1:
        decoded=rebuild.view.lzo1x_decode(raw,flags>>2,limit=128*1024**2)
    elif compression==0:
        decoded=raw
    else:
        raise ValueError('Non-FOV unsupported compression '+key)
    if hashlib.sha256(decoded).hexdigest()!=expected_sha256:
        raise ValueError('Non-FOV decoded manifest digest mismatch '+key)
    return compression

def verify_fov_payload(key,raw,source,desired):
    """Compare original and final FCB independently of the writer's edits."""
    layout=rebuild.view.fcb_layout(source)
    if len(raw)!=len(source) or rebuild.view.fcb_layout(raw)!=layout:
        raise ValueError('FOV output structure mismatch '+key)
    fields=layout[1]; allowed=set()
    for pair,wanted in desired.items():
        found=[x for x in fields if (x[1],x[2])==pair]
        if len(found)!=1 or found[0][4]!=4 or found[0][5]:
            raise ValueError('FOV field identity mismatch '+key)
        start=found[0][3]
        if struct.unpack_from('<f',raw,start)[0]!=wanted:
            raise ValueError('FOV output value mismatch '+key)
        allowed.update(range(start,start+4))
    if any(a!=b and i not in allowed for i,(a,b) in enumerate(zip(source,raw))):
        raise ValueError('Unrelated FCB bytes changed '+key)

def verify(base,output,weapons=None,level=95,*,vehicle_fov=None,mount_fov=None):
    base=pathlib.Path(base).resolve();output=pathlib.Path(output).resolve()
    if output.exists() or output.is_relative_to(base.parent):
        raise ValueError('Report must be new and outside game directory')
    if weapons and output.is_relative_to(pathlib.Path(weapons).resolve()):
        raise ValueError('Report must be outside weapon source')
    targets=rebuild.view.pinned_targets(level)
    vehicle_levels=vehicle['selected'](vehicle_fov,mount_fov)
    if vehicle_levels and weapons:raise ValueError('Combined vehicle and Weapons staging not verified')
    vehicle_targets={h:(kind,value) for kind,value in vehicle_levels.items() for h in vehicle['KEYS'][kind]}
    b=rebuild.b;v=rebuild.view
    expected={h:'base' for h in b.M['entries']['base']}
    if weapons:
        expected.update({h:'weapons' for h in b.M['delta']['weapons']})
    expected.update({h:'viewmodel' for h in targets})
    if expected.keys() & vehicle_targets.keys():raise ValueError('Vehicle FOV resource collision')
    expected.update({h:'vehicle_fov' for h in vehicle_targets})
    report={'schema':1,'requested_degrees':level,'weapons':bool(weapons),'expected_resources':len(expected),'expected_viewmodel_targets':240,'game_writes':False,'game_effect_verified':False,'archive_precedence_verified':False,'all_verified':False}
    if vehicle_levels:report.update({'vehicle_levels':vehicle_levels,'expected_vehicle_mount_targets':len(vehicle_targets)})
    try:
        git=subprocess.run(['git','rev-parse','HEAD'],cwd=ROOT,capture_output=True,text=True,check=False)
        report['commit']=git.stdout.strip() if git.returncode==0 else None
    except OSError:report['commit']=None
    tmp=None
    try:
        with tempfile.TemporaryDirectory(prefix='fc4-viewmodel-',dir=output.parent) as tmp:
            staged=pathlib.Path(tmp)/'staged'
            args=SimpleNamespace(base=base,graphics=None,weapons=weapons,blood=None,golden=None,output=staged,vehicle_fov=vehicle_fov,mount_fov=mount_fov)
            settings=rebuild.parse('viewmodel_fov='+str(level)+'\n'+('weapons=on\n' if weapons else ''))
            result=rebuild.rebuild(settings,args)
            report['build']=result['native']
            if (staged/'packages').exists():raise ValueError('Unexpected external package output')
            fat=staged/'native'/'patch_hd.fat';dat=fat.with_suffix('.dat')
            platform,index=b.index(fat,dat)
            if platform!=769 or set(index)!=set(expected):raise ValueError('Output index mismatch')
            output_targets={};output_vehicle={};unchanged=0;compressed=0;uncompressed=0
            original_viewmodel,_=v.read_stock_targets(base,targets)
            original_vehicle=vehicle['read_sources'](base,vehicle_levels,vars(v)) if vehicle_levels else {}
            sources={'base':b.pair(base,'base')}
            if weapons:sources['weapons']=b.pair(weapons,'weapons')
            source_indexes={name:b.index(*pair)[1] for name,pair in sources.items()}
            with contextlib.ExitStack() as stack:
                f=stack.enter_context(dat.open('rb'))
                source_files={name:stack.enter_context(pair[1].open('rb')) for name,pair in sources.items()}
                for h,(flags,offset,size) in sorted(index.items()):
                    f.seek(offset);raw=f.read(size)
                    if len(raw)!=size:raise ValueError('Output payload truncated '+h)
                    source=expected[h]
                    if source not in ('viewmodel','vehicle_fov'):
                        kind=verify_non_fov(h,raw,flags,source_files[source],source_indexes[source][h],b.M['entries'][source][h])
                        compressed+=int(kind==1);uncompressed+=int(kind==0)
                        unchanged+=1;continue
                    if flags!=0:raise ValueError('FOV resource not stored raw '+h)
                    if source=='vehicle_fov':
                        kind,value=vehicle_targets[h]
                        verify_fov_payload(h,raw,original_vehicle[h],dict.fromkeys(vehicle['PAIRS'],value))
                        output_vehicle[h]=raw
                        continue
                    original=original_viewmodel[h]
                    if weapons and h in b.M['delta']['weapons']:
                        x,off,length=source_indexes['weapons'][h]
                        source_files['weapons'].seek(off)
                        original=source_files['weapons'].read(length)
                        if x!=0 or len(original)!=length or hashlib.sha256(original).hexdigest()!=b.M['entries']['weapons'][h]:
                            raise ValueError('Weapon source mismatch '+h)
                    verify_fov_payload(h,raw,original,dict(zip(v.PAIRS,targets[h])))
                    output_targets[h]=raw
            agg=v.aggregate_payloads(output_targets)
            if agg!=result['native']['viewmodel']['output_payload_aggregate_sha256']:
                raise ValueError('FOV output aggregate mismatch')
            if set(output_targets)!=set(targets) or set(output_vehicle)!=set(vehicle_targets):raise ValueError('FOV output target coverage mismatch')
            if vehicle_levels:
                vehicle_agg=v.aggregate_payloads(output_vehicle)
                if vehicle_agg!=result['native']['vehicle_fov']['output_payload_aggregate_sha256']:
                    raise ValueError('Vehicle output aggregate mismatch')
                report.update({'verified_vehicle_mount_targets':len(output_vehicle),'verified_vehicle_targets':sum(kind=='vehicle' for kind,_ in vehicle_targets.values()),'verified_mount_targets':sum(kind=='mount' for kind,_ in vehicle_targets.values()),'vehicle_output_payload_aggregate_sha256':vehicle_agg})
            report['unrelated_fcb_bytes_verified']=True
            report.update({'verified_resources':len(index),'unchanged_non_fov_resources':unchanged,'unchanged_compressed_resources':compressed,'unchanged_raw_resources':uncompressed,'manifest_digest_domain':'decoded','stored_payloads_and_metadata_verified':True,'verified_viewmodel_targets':len(output_targets),'verified_fov_fields':2*(len(output_targets)+len(output_vehicle)),'output_payload_aggregate_sha256':agg,'archive_sha256':{'fat':b.sha(fat),'dat':b.sha(dat)},'all_verified':True})
    except Exception as exc:
        report.update({'error':str(exc),'traceback':traceback.format_exc(),'all_verified':False})
    finally:
        if tmp is not None:report['temporary_output_removed']=not pathlib.Path(tmp).exists()
    with output.open('x',encoding='utf-8') as f:json.dump(report,f,indent=2);f.write('\n')
    return report

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--data-dir',required=True);p.add_argument('--output',required=True)
    p.add_argument('--weapons',help='Optional extracted pinned Weapons FAT/DAT directory')
    p.add_argument('--fov',type=int,choices=rebuild.view.LEVELS,default=95)
    p.add_argument('--vehicle-fov',type=int,choices=rebuild.view.LEVELS)
    p.add_argument('--mount-fov',type=int,choices=rebuild.view.LEVELS)
    a=p.parse_args();result=verify(a.data_dir,a.output,a.weapons,a.fov,vehicle_fov=a.vehicle_fov,mount_fov=a.mount_fov)
    print('PASS' if result['all_verified'] else 'FAIL: '+result.get('error','unknown'))
    raise SystemExit(0 if result['all_verified'] else 1)
