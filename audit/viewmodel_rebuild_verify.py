"""End-to-end local Viewmodel reconstruction. No game writes, no payload export.
Builds a temporary archive outside the game, independently verifies all keys,
payload hashes and both FOV fields, then removes the temporary archive.
"""
import argparse,hashlib,json,pathlib,struct,subprocess,sys,tempfile,traceback
from types import SimpleNamespace
ROOT=pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0,str(ROOT/'settings'))
import rebuild

def verify(base,output,weapons=None,level=95):
    base=pathlib.Path(base).resolve();output=pathlib.Path(output).resolve()
    if output.exists() or output.is_relative_to(base.parent):
        raise ValueError('Report must be new and outside game directory')
    if weapons and output.is_relative_to(pathlib.Path(weapons).resolve()):
        raise ValueError('Report must be outside weapon source')
    targets=rebuild.view.pinned_targets(level)
    b=rebuild.b;v=rebuild.view
    expected={h:'base' for h in b.M['entries']['base']}
    if weapons:
        expected.update({h:'weapons' for h in b.M['delta']['weapons']})
    expected.update({h:'viewmodel' for h in targets})
    report={'schema':1,'requested_degrees':level,'weapons':bool(weapons),'expected_resources':len(expected),'expected_viewmodel_targets':240,'game_writes':False,'game_effect_verified':False,'archive_precedence_verified':False,'all_verified':False}
    try:
        git=subprocess.run(['git','rev-parse','HEAD'],cwd=ROOT,capture_output=True,text=True,check=False)
        report['commit']=git.stdout.strip() if git.returncode==0 else None
    except OSError:report['commit']=None
    try:
        with tempfile.TemporaryDirectory(prefix='fc4-viewmodel-',dir=output.parent) as tmp:
            staged=pathlib.Path(tmp)/'staged'
            args=SimpleNamespace(base=base,graphics=None,weapons=weapons,blood=None,golden=None,output=staged)
            settings=rebuild.parse('viewmodel_fov='+str(level)+'\n'+('weapons=on\n' if weapons else ''))
            result=rebuild.rebuild(settings,args)
            report['build']=result['native']
            if (staged/'packages').exists():raise ValueError('Unexpected external package output')
            fat=staged/'native'/'patch_hd.fat';dat=fat.with_suffix('.dat')
            platform,index=b.index(fat,dat)
            if platform!=769 or set(index)!=set(expected):raise ValueError('Output index mismatch')
            output_targets={};unchanged=0
            with dat.open('rb') as f:
                for h,(flags,offset,size) in sorted(index.items()):
                    f.seek(offset);raw=f.read(size)
                    if len(raw)!=size:raise ValueError('Output payload truncated '+h)
                    source=expected[h]
                    if source!='viewmodel':
                        if hashlib.sha256(raw).hexdigest()!=b.M['entries'][source][h]:
                            raise ValueError('Non-FOV resource mismatch '+h)
                        unchanged+=1;continue
                    if flags!=0:raise ValueError('FOV resource not stored raw '+h)
                    nodes,fields,links=v.fcb_layout(raw)
                    for pair,wanted in zip(v.PAIRS,targets[h]):
                        found=[x for x in fields if (x[1],x[2])==pair]
                        if len(found)!=1 or found[0][4]!=4 or struct.unpack_from('<f',raw,found[0][3])[0]!=wanted:
                            raise ValueError('FOV output value mismatch '+h)
                    output_targets[h]=raw
            agg=v.aggregate_payloads(output_targets)
            if agg!=result['native']['viewmodel']['output_payload_aggregate_sha256']:
                raise ValueError('FOV output aggregate mismatch')
            report.update({'verified_resources':len(index),'unchanged_non_fov_resources':unchanged,'verified_viewmodel_targets':len(output_targets),'verified_fov_fields':2*len(output_targets),'output_payload_aggregate_sha256':agg,'archive_sha256':{'fat':b.sha(fat),'dat':b.sha(dat)},'all_verified':True})
        report['temporary_output_removed']=not pathlib.Path(tmp).exists()
    except Exception as exc:
        report.update({'error':str(exc),'traceback':traceback.format_exc(),'all_verified':False})
    with output.open('x',encoding='utf-8') as f:json.dump(report,f,indent=2);f.write('\n')
    return report

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--data-dir',required=True);p.add_argument('--output',required=True)
    p.add_argument('--weapons',help='Optional extracted pinned Weapons FAT/DAT directory')
    p.add_argument('--fov',type=int,choices=rebuild.view.LEVELS,default=95)
    a=p.parse_args();result=verify(a.data_dir,a.output,a.weapons,a.fov)
    print('PASS' if result['all_verified'] else 'FAIL: '+result.get('error','unknown'))
    raise SystemExit(0 if result['all_verified'] else 1)
