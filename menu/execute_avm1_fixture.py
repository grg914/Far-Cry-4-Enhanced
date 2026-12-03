"""Execute the original AS2 controller with a mock host in pinned Ruffle.

Linux CI only; isolated SWF, no original game assets or engine. Fail unless
each exact trace case is observed in order and one final pass marker appears.
"""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import signal
import subprocess
import tempfile
import time
from compile_avm1 import ROOT, SOURCE, CLASS_NAME, LIMIT, wrapped_source, inspect, digest
from avm1_module_fixture import transplant

CASES=("invalid-id","open-row","bind","invalid-value","stage","focus-lease",
       "apply-retry","apply","stage-off","reset","rebind","close-retry","close-discard",
       "reopen","backend-fault")
EXPECTED=["FC4_AVM1_CASE:"+c for c in CASES]+["FC4_AVM1_PASS"]
MARKER=re.compile(r"\bavm_trace:\s*(FC4_AVM1_(?:CASE:[a-z-]+|FAIL:[a-z-]+|PASS))\s*$")

def markers(log):
    return [m.group(1) for line in log.splitlines() if (m:=MARKER.search(line))]

def run(compiler,paths,ruffle,output):
    compiler=compiler.resolve(strict=True)
    ruffle=ruffle.resolve(strict=True)
    paths=[x.resolve(strict=True) for x in paths]
    if not output.is_dir():raise ValueError("compile output must exist")
    report_path=output/"execution-report.json"
    if report_path.exists():raise ValueError("execution report already exists")
    with tempfile.TemporaryDirectory(prefix="fc4-avm1-exec-") as directory:
        p=Path(directory)
        cls=p/(CLASS_NAME+".as")
        source=SOURCE.read_bytes()
        # Compile the fixture against a deliberately nonfunctional class.
        # Replace that stub's initializer with the separately built module.
        cls.write_text("class "+CLASS_NAME+" {\n"
            "static function FC4CreateFpsRowController(host, rowId) {\n"
            'trace("FC4_STUB_MUST_NOT_RUN"); return null;\n}\n}\n',encoding="utf-8")
        fixture=p/"FC4Avm1Fixture.as"
        shutil.copyfile(ROOT/fixture.name,fixture)
        movie=p/"fixture.swf"
        args=[str(compiler),"-version","8","-header","320:180:12","-main","-swf",str(movie)]
        for cp in paths:args+=["-cp",str(cp)]
        subprocess.run(args+[str(cls),str(fixture)],cwd=p,check=True,timeout=60)
        with movie.open("rb") as f:stub=f.read(LIMIT+1)
        with (output/"FC4EnhancedFpsRow.swf").open("rb") as f:module=f.read(LIMIT+1)
        build=json.loads((output/"build-report.json").read_text(encoding="utf-8"))
        if build.get("source_sha256")!=digest(source) or build.get("normalized_swf_sha256")!=digest(module):
            raise ValueError("compiled module/source identity mismatch")
        swf,relocation=transplant(module,stub)
        (output/"relocation-report.json").write_text(json.dumps(relocation,indent=2)+"\n",encoding="utf-8")
        movie.write_bytes(swf)
        log=p/"ruffle.log"
        env=os.environ.copy()
        runtime=p/"runtime";runtime.mkdir(mode=0o700)
        env.update({"RUST_LOG":"warn,avm_trace=info","NO_COLOR":"1","XDG_RUNTIME_DIR":str(runtime),
                    "LIBGL_ALWAYS_SOFTWARE":"1","XDG_CONFIG_HOME":str(p/"config"),
                    "XDG_DATA_HOME":str(p/"data"),"XDG_CACHE_HOME":str(p/"cache")})
        # Prevent large core dumps if the emulator itself crashes.
        import resource
        resource.setrlimit(resource.RLIMIT_CORE,(0,0))
        with log.open("wb") as sink:
            process=subprocess.Popen(["xvfb-run","-a","-s","-screen 0 1024x768x24",str(ruffle),"--no-gui","--graphics","vulkan",str(movie)],
                cwd=p,env=env,stdout=sink,stderr=subprocess.STDOUT,start_new_session=True)
            try:
                deadline=time.monotonic()+40
                while time.monotonic()<deadline:
                    if log.stat().st_size>2*1024*1024:raise ValueError("excessive VM output")
                    actual=markers(log.read_text(errors="replace"))
                    if actual!=EXPECTED[:len(actual)] or actual==EXPECTED or process.poll() is not None:break
                    time.sleep(0.15)
            finally:
                # Terminate the entire virtual-display/player process group.
                try:os.killpg(process.pid,signal.SIGTERM)
                except ProcessLookupError:pass
                try:process.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    try:os.killpg(process.pid,signal.SIGKILL)
                    except ProcessLookupError:pass
                    process.wait(timeout=5)
        trace=log.read_text(errors="replace")
        (output/"ruffle-trace.log").write_text(trace,encoding="utf-8")
        actual=markers(trace)
        if actual!=EXPECTED or "FC4_STUB_MUST_NOT_RUN" in trace:
            print(trace[-12000:])
            raise ValueError("AVM1 fixture did not emit expected cases: "+repr(actual))
        report={"fixture_execution_verified":True,"vm":"Ruffle 0.7.1 desktop",
                "source_sha256":digest(source),"fixture_sha256":digest(fixture.read_bytes()),
                "fixture_swf_sha256":digest(swf),"case_count":len(CASES),"cases":list(CASES),
                "separate_module_execution":True,"relocation":relocation,
                "native_binding_verified":False,"scaleform_verified":False,"deployable":False}
        report_path.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
        return report

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--compiler",required=True,type=Path)
    p.add_argument("--classpath",required=True,type=Path,action="append")
    p.add_argument("--ruffle",required=True,type=Path)
    p.add_argument("--output",required=True,type=Path)
    a=p.parse_args()
    try:print(json.dumps(run(a.compiler,a.classpath,a.ruffle,a.output),indent=2))
    except (OSError,ValueError,subprocess.SubprocessError) as e:p.error(str(e))
if __name__=="__main__":main()
