"""Local validation only: no GitHub Actions, downloads, game installation or launch."""
import argparse,json,os,pathlib,shutil,subprocess,sys,time
ROOT=pathlib.Path(__file__).resolve().parent.parent

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--output',required=True,help='New directory for logs and JSON')
    p.add_argument('--data-dir',help='Optional installed data_win32: read-only 46-target probe')
    p.add_argument('--native',action='store_true',help='Build and test native runtime locally')
    p.add_argument('--minhook',help='Existing pinned MinHook source checkout (Windows native build)')
    p.add_argument('--streamline-include',help='Existing pinned Streamline include directory; builds full adapter')
    a=p.parse_args();out=pathlib.Path(a.output).resolve()
    if a.data_dir and out.is_relative_to(pathlib.Path(a.data_dir).resolve().parent):
        p.error('output must be outside game directory')
    out.mkdir(parents=True,exist_ok=False)
    runs=[]
    env=os.environ.copy();env['PYTHONDONTWRITEBYTECODE']='1'
    def run(name,cmd):
        print('Running '+name,flush=True);start=time.monotonic()
        with (out/(name+'.log')).open('wb') as f:
            try:
                code=subprocess.run([str(x) for x in cmd],cwd=ROOT,env=env,stdout=f,stderr=subprocess.STDOUT,check=False).returncode
            except OSError as e:
                f.write(str(e).encode('utf-8'));code=127
        runs.append({'name':name,'exit_code':code,'seconds':round(time.monotonic()-start,3),'log':name+'.log'})
        print(name+': '+('PASS' if code==0 else 'FAIL'),flush=True)
        return code==0
    def skip(name,reason):runs.append({'name':name,'skipped':reason})
    git=shutil.which('git')
    head=None
    if git:
        result=subprocess.run([git,'rev-parse','HEAD'],cwd=ROOT,capture_output=True,text=True)
        if result.returncode==0:head=result.stdout.strip()
        run('git-status',[git,'status','--short'])
    run('audit',[sys.executable,'-m','unittest','discover','-s','audit','-p','test_*.py'])
    run('settings',[sys.executable,'-m','unittest','discover','-s','settings','-p','test_*.py'])
    node=shutil.which('node');lua=shutil.which('lua5.1') or shutil.which('lua51')
    if node:run('as2-fixture',[node,'menu/test_enhanced_fps_row.js'])
    else:skip('as2-fixture','Node.js not installed')
    if lua:run('lua51-fixture',[lua,'menu/test_enhanced_fov_native.lua'])
    else:skip('lua51-fixture','Lua 5.1 not found')
    if a.data_dir:run('viewmodel-payload',[sys.executable,'audit/viewmodel_payload_probe.py','--data-dir',a.data_dir,'--output',out/'FC4-viewmodel-payload.json'])
    else:skip('viewmodel-payload','no data directory requested')
    def pinned_checkout(name,path,sha):
        if not git:skip(name,'git unavailable');return False
        r=subprocess.run([git,'-C',str(path),'rev-parse','HEAD'],capture_output=True,text=True)
        status=subprocess.run([git,'-C',str(path),'status','--porcelain'],capture_output=True,text=True)
        ok=r.returncode==0 and r.stdout.strip()==sha and status.returncode==0 and not status.stdout.strip()
        runs.append({'name':name,'exit_code':0 if ok else 1,'expected_commit':sha})
        return ok
    cmake=shutil.which('cmake');ctest=shutil.which('ctest')
    native=out/'build-native';native_ok=False
    def build(name,source,dest,args):
        if not cmake or not ctest:
            runs.append({'name':name+'-tools','exit_code':127,'reason':'CMake/CTest missing'});return False
        config=[cmake,'-S',source,'-B',dest,'-DCMAKE_BUILD_TYPE=Release',*args]
        if os.name=='nt':config+=['-A','x64']
        if not run(name+'-configure',config):return False
        if not run(name+'-build',[cmake,'--build',dest,'--config','Release']):return False
        return run(name+'-test',[ctest,'--test-dir',dest,'-C','Release','--output-on-failure'])
    if a.native:
        args=[];ready=True
        if os.name=='nt':
            if not a.minhook:
                runs.append({'name':'minhook-pin','exit_code':1,'reason':'--minhook required on Windows'});ready=False
            else:
                ready=pinned_checkout('minhook-pin',a.minhook,'c3fcafdc10146beb5919319d0683e44e3c30d537')
                args.append('-DMINHOOK_SOURCE_DIR='+str(pathlib.Path(a.minhook).resolve()))
        if ready:native_ok=build('native',ROOT/'native-runtime',native,args)
    else:skip('native','not requested')
    if a.streamline_include:
        inc=pathlib.Path(a.streamline_include).resolve()
        if pinned_checkout('streamline-pin',inc,'625db07d4bca5abc67d781c42af7e7fb0761f1b6'):
            args=['-DSTREAMLINE_INCLUDE_DIR='+str(inc)]
            if os.name=='nt' and native_ok:args.append('-DFC4_NATIVE_BRIDGE_BUILD='+str(native))
            build('adapter',ROOT,out/'build-full',args)
    else:skip('adapter','not requested')
    skip('avm1-emulator','requires separately pinned MTASC and Ruffle; not run by this runner')
    failed=[x for x in runs if x.get('exit_code',0)!=0]
    report={'schema':1,'commit':head,'platform':sys.platform,'runs':runs,'requested_checks_passed':not failed,'all_ci_jobs_reproduced':False,'game_effect_verified':False}
    (out/'local-validation.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
    print('Report: '+str(out/'local-validation.json'))
    return 1 if failed else 0
if __name__=='__main__':raise SystemExit(main())
