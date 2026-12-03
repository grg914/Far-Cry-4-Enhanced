"""Stage a strictly local private NVIDIA runtime candidate; never install it.

No DLL is executed, downloaded, distributed or published. Exact byte pins
are from the already audited private payload and the C++ runtime loader.
Hash identity is not Authenticode trust, license clearance, or a functional
game test. Output is not a release. Caller must use private local folders,
exclude other writers, and independently establish permission to copy.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import stat
import tempfile
import shutil

PINS = {
    "sl.interposer.dll": {
        "bytes": 652928,
        "sha256": "b1d7395aebd7b9722841d64dcf7433680020b6a8e421f851c16d5ba0c2182edf"
    },
    "sl.common.dll": {
        "bytes": 843904,
        "sha256": "38eea3b4209afc455636ea372b5933d65fcc13becec6c84d101dcfc4d8648f75"
    },
    "sl.dlss.dll": {
        "bytes": 422016,
        "sha256": "18871eea87c90345da97d8109faa81ea7d5840e8d99b51b55b0e46cfa177f84e"
    },
    "nvngx_dlss.dll": {
        "bytes": 58956912,
        "sha256": "d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e"
    },
    "sl.reflex.dll": {
        "bytes": 388736,
        "sha256": "443577e869352436ff7ec8f4d9c90418d3e95368436ce219261e0f4f07a38122"
    },
    "sl.pcl.dll": {
        "bytes": 360064,
        "sha256": "5698c38e722318681f215c9fe68e45b9bedd51378acc699d8eee26e961e57770"
    }
}
BASE=("sl.interposer.dll","sl.common.dll","sl.dlss.dll","nvngx_dlss.dll")
REFLEX=("sl.reflex.dll","sl.pcl.dll")
MAX_FILE=256*1024*1024
REPARSE_POINT=0x400

def regular(p):
    s=p.lstat()
    if (not stat.S_ISREG(s.st_mode) or getattr(s,"st_file_attributes",0)&REPARSE_POINT
        or s.st_nlink!=1):
        raise ValueError("selected input must be a regular nonlinked file: "+p.name)
    return s

def directory(p):
    s=p.lstat()
    if not stat.S_ISDIR(s.st_mode) or getattr(s,"st_file_attributes",0)&REPARSE_POINT:
        raise ValueError("expected ordinary directory")
    return p.resolve(strict=True)

def copy_verified(source,dest,pin):
    before=regular(source)
    n=pin["bytes"]
    if type(n) is not int or not 0<n<=MAX_FILE or before.st_size!=n:
        raise ValueError("unexpected file size: "+source.name)
    h=hashlib.sha256()
    total=0
    with source.open("rb") as f,dest.open("xb") as out:
        opened=os.fstat(f.fileno())
        if not os.path.samestat(before,opened) or opened.st_size!=n:
            raise ValueError("source identity changed: "+source.name)
        while True:
            chunk=f.read(1024*1024)
            if not chunk:break
            total+=len(chunk)
            if total>n:raise ValueError("source grew: "+source.name)
            h.update(chunk);out.write(chunk)
        if total!=n or h.hexdigest()!=pin["sha256"]:
            raise ValueError("SHA256 mismatch: "+source.name)
        after=os.fstat(f.fileno())
        if (after.st_size!=n or after.st_mtime_ns!=opened.st_mtime_ns or
            not os.path.samestat(after,regular(source))):
            raise ValueError("source changed: "+source.name)
        out.flush();os.fsync(out.fileno())
    # Verify actual staged bytes independently of the source read.
    check=hashlib.sha256()
    with dest.open("rb") as f:
        for chunk in iter(lambda:f.read(1024*1024),b""):check.update(chunk)
    if dest.stat().st_size!=n or check.hexdigest()!=pin["sha256"]:
        raise ValueError("staged file verification failed: "+dest.name)
    return {"bytes":n,"sha256":check.hexdigest()}

def stage(source,output,reflex=False):
    source=directory(source)
    parent=directory(output.absolute().parent)
    output=parent/output.name
    if output==source or source in output.parents or output in source.parents:
        raise ValueError("source and output must be separate directories")
    if output.exists() or output.is_symlink():raise ValueError("output already exists")
    selected=BASE+REFLEX if reflex else BASE
    entries={}
    for i,p in enumerate(source.iterdir()):
        if i>=1024:raise ValueError("source directory entry limit")
        key=p.name.casefold()
        if key not in selected:continue
        if key in entries:raise ValueError("ambiguous selected DLL name: "+key)
        entries[key]=p
    if set(entries)!=set(selected):
        raise ValueError("missing selected DLLs: "+", ".join(sorted(set(selected)-set(entries))))
    # Stage outside the source. Caller excludes concurrent writers and must
    # choose a private destination. Never replace an existing destination.
    with tempfile.TemporaryDirectory(prefix=".fc4-private-",dir=parent) as tmp:
        candidate=Path(tmp)/"payload";candidate.mkdir()
        files={name:copy_verified(entries[name],candidate/name,PINS[name]) for name in selected}
        report={"schema":1,"scope":"private local staging only","files":files,
                "reflex_requested":reflex,"hashes_verified":True,
                "authenticode_verified":False,"license_verified":False,
                "dependency_closure_verified":False,"game_runtime_verified":False,
                "deployable":False}
        with (candidate/"private-payload-report.json").open("x",encoding="utf-8") as f:
            json.dump(report,f,indent=2,sort_keys=True);f.write("\n")
        if output.exists() or output.is_symlink():raise ValueError("output already exists")
        candidate.rename(output)
    return report

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("source",type=Path)
    p.add_argument("output",type=Path)
    p.add_argument("--with-reflex",action="store_true")
    p.add_argument("--confirm-private",action="store_true",
        help="attest private local use, permission to copy and exclusive folder access")
    a=p.parse_args()
    if not a.confirm_private:p.error("--confirm-private required")
    try:print(json.dumps(stage(a.source,a.output,a.with_reflex),indent=2))
    except (OSError,ValueError) as e:p.error(str(e))
if __name__=="__main__":main()
