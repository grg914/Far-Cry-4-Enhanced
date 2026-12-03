"""Read-only Windows x64 prerequisite inventory for a staged private payload.

No game or NVIDIA DLL is loaded; no network, installation or signature trust
claim. A present AMD64 PE file is not proof of loader availability, version
compatibility, API-set resolution, Authenticode or transitive closure.
"""
import argparse
import ctypes
import hashlib
import json
import os
from pathlib import Path
import platform
import struct
from stage_private_runtime import BASE, REFLEX, PINS, MAX_FILE, regular, directory

# Union of ordinary imports in the four pinned SR/DLAA files. The two
# optional Reflex/PCL files introduce no additional ordinary module names.
SYSTEM_DLLS = (
    "advapi32.dll", "d3d12.dll", "dbghelp.dll", "dxgi.dll", "kernel32.dll",
    "msvcp140.dll", "ole32.dll", "shell32.dll", "user32.dll",
    "vcruntime140.dll", "vcruntime140_1.dll", "version.dll",
    # UCRT host candidate, not a proof of API-set contract resolution.
    "ucrtbase.dll",
)
UCRT_CONTRACTS = tuple("api-ms-win-crt-"+x+"-l1-1-0.dll" for x in
    ("convert", "environment", "filesystem", "heap", "locale", "math",
     "runtime", "stdio", "string", "time", "utility"))

def windows_system_directory():
    if os.name!="nt" or struct.calcsize("P")!=8 or platform.machine().upper() not in ("AMD64","X86_64"):
        raise ValueError("native Windows x64 Python required")
    fn=ctypes.WinDLL("kernel32",use_last_error=True).GetSystemDirectoryW
    fn.argtypes=(ctypes.POINTER(ctypes.c_wchar),ctypes.c_uint)
    fn.restype=ctypes.c_uint
    buf=ctypes.create_unicode_buffer(32768)
    n=fn(buf,len(buf))
    if n==0 or n>=len(buf):raise OSError("GetSystemDirectoryW failed")
    p=Path(buf.value)
    if not p.is_absolute() or not p.is_dir():raise ValueError("invalid system directory")
    return p

def verify_pinned(path,pin):
    before=regular(path)
    n=pin["bytes"]
    if not 0<n<=MAX_FILE or before.st_size!=n:
        raise ValueError("unexpected file size: "+path.name)
    h=hashlib.sha256()
    count=0
    with path.open("rb") as f:
        opened=os.fstat(f.fileno())
        if not os.path.samestat(before,opened) or opened.st_size!=n:
            raise ValueError("payload identity changed: "+path.name)
        while True:
            b=f.read(1024*1024)
            if not b:break
            count+=len(b)
            if count>n:raise ValueError("payload grew: "+path.name)
            h.update(b)
        after=os.fstat(f.fileno())
    if (count!=n or h.hexdigest()!=pin["sha256"] or
        after.st_size!=n or after.st_mtime_ns!=opened.st_mtime_ns or
        not os.path.samestat(after,regular(path))):
        raise ValueError("payload hash or identity changed: "+path.name)
    return {"bytes":n,"sha256":h.hexdigest()}

def system_dll_status(path):
    # Do not reject hardlinks here: Windows servicing uses them. Do not
    # execute or map the DLL. Inspect only bounded header fields.
    try:
        with path.open("rb") as f:
            dos=f.read(64)
            if len(dos)!=64 or dos[:2]!=b"MZ":return "not_amd64_pe_dll"
            offset=struct.unpack_from("<I",dos,60)[0]
            if not 64<=offset<=1048576:return "not_amd64_pe_dll"
            f.seek(offset)
            pe=f.read(26)
            if len(pe)!=26 or pe[:4]!=b"PE\0\0":return "not_amd64_pe_dll"
            machine=struct.unpack_from("<H",pe,4)[0]
            size,flags,magic=struct.unpack_from("<HHH",pe,20)
            if machine!=0x8664 or size<2 or not flags&0x2000 or magic!=0x20b:
                return "not_amd64_pe_dll"
            return "present_amd64_pe_header"
    except FileNotFoundError:return "missing"
    except OSError:return "unreadable"

def inspect(payload,system,reflex=False):
    payload=directory(payload)
    if not system.is_dir():raise ValueError("system directory missing")
    selected=BASE+REFLEX if reflex else BASE
    entries={}
    for i,p in enumerate(payload.iterdir()):
        if i>=1024:raise ValueError("payload directory entry limit")
        key=p.name.casefold()
        if not key.endswith(".dll"):continue
        if key not in selected:raise ValueError("unexpected payload DLL: "+key)
        if key in entries:raise ValueError("ambiguous payload DLL: "+key)
        entries[key]=p
    if set(entries)!=set(selected):raise ValueError("missing selected DLLs: "+", ".join(sorted(set(selected)-set(entries))))
    files={name:verify_pinned(entries[name],PINS[name]) for name in selected}
    system_status={name:system_dll_status(system/name) for name in SYSTEM_DLLS}
    complete=all(x=="present_amd64_pe_header" for x in system_status.values())
    return {"schema":1,"scope":"read-only prerequisite inventory, not loader verification",
            "reflex_requested":reflex,"files":files,"hashes_verified":True,
            "system_directory_file_headers":system_status,
            "system_file_prerequisite_headers_present":complete,
            "ucrt_contracts_not_resolved":list(UCRT_CONTRACTS),
            "unresolved_delay_imports":[{"importer":"sl.common.dll","name":"nvlowlatencyvk.dll",
                                         "required_in_d3d11_verified":False}],
            "authenticode_verified":False,"license_verified":False,
            "dependency_closure_verified":False,"dynamic_loads_verified":False,
            "game_runtime_verified":False,"deployable":False}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("payload",type=Path,help="existing isolated staging directory")
    p.add_argument("--with-reflex",action="store_true")
    p.add_argument("--confirm-private",action="store_true",
                   help="attest private local use and exclusive directory access")
    a=p.parse_args()
    if not a.confirm_private:p.error("--confirm-private required")
    try:
        result=inspect(a.payload,windows_system_directory(),a.with_reflex)
        print(json.dumps(result,indent=2,sort_keys=True))
        if not result["system_file_prerequisite_headers_present"]:return 2
        return 0
    except (ValueError,OSError) as e:p.error(str(e))

if __name__=="__main__":
    raise SystemExit(main())
