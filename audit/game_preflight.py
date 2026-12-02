"""Read-only PE32 and PE32+ compatibility inventory. Does not load or modify any DLL."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

MAX_FILE = 256 * 1024 * 1024
REQUIRED = {
    "farcry4.exe": "e98d3077382b42a22f80d477e454b4f757e474ca56304b2c2e3d88fe7309fa2d",
    "fc64.dll": "0c5ddf37657cd82afbb46f418616d38fea5a8014fc61c40ee18cc8c9677d44c2",
}
SUPPORTED = {"D3D11CreateDevice", "D3D11CreateDeviceAndSwapChain"}
CONFLICT = {"d3d11.dll", "dxgi.dll", "fc4enhanced.dll", "fc4d3d11bridge.dll"}

def inspect_pe(data):
    def unpack(fmt, off):
        if off < 0 or off + struct.calcsize(fmt) > len(data):
            raise ValueError("truncated PE")
        return struct.unpack_from(fmt, data, off)
    if data[:2] != b"MZ":
        raise ValueError("not MZ")
    pe, = unpack("<I", 0x3c)
    if data[pe:pe+4] != b"PE\0\0":
        raise ValueError("not PE")
    machine, sections, _, _, _, opt_size, _ = unpack("<HHIIIHH", pe+4)
    opt = pe+24
    magic, = unpack("<H", opt)
    if (machine, magic) == (0x8664, 0x20b):
        arch, dir_start, width, fmt = "x64", 112, 8, "<Q"
    elif (machine, magic) == (0x14c, 0x10b):
        arch, dir_start, width, fmt = "x86", 96, 4, "<I"
    else:
        raise ValueError("unsupported PE machine/magic")
    if not 1 <= sections <= 96 or opt_size < dir_start or opt+opt_size+40*sections > len(data):
        raise ValueError("invalid header")
    n_dirs, = unpack("<I", opt+dir_start-4)
    if n_dirs > (opt_size-dir_start)//8:
        raise ValueError("invalid directory count")
    header_size, = unpack("<I", opt+60)
    table = []
    for i in range(sections):
        virtual, va, raw_size, raw = unpack("<IIII", opt+opt_size+40*i+8)
        if raw_size and raw+raw_size > len(data):
            raise ValueError("truncated section")
        table.append((va, raw_size, raw))
    def offset(rva, size=1):
        if rva < header_size and rva+size <= min(header_size,len(data)):
            return rva
        for va, n, raw in table:
            if va <= rva and rva+size <= va+n:
                return raw+rva-va
        raise ValueError("unmapped RVA")
    def string(rva):
        # Bound strings and require one contiguous file-backed section range.
        start = offset(rva)
        end = data.find(b"\0", start, min(len(data),start+512))
        if end < 0 or offset(rva,end-start+1) != start:
            raise ValueError("invalid string")
        return data[start:end].decode("ascii")
    def thunks(rva):
        out = []
        for i in range(65536):
            value, = unpack(fmt, offset(rva+i*width,width))
            if not value:
                return out
            if value & (1<<(width*8-1)):
                out.append("#"+str(value&0xffff))
            else:
                out.append(string(value+2))
        raise ValueError("unterminated imports")
    def directory(index):
        if n_dirs <= index:
            return 0,0
        if opt_size < dir_start+8*(index+1):
            raise ValueError("invalid directory table")
        return unpack("<II",opt+dir_start+8*index)
    result = []
    for index, stride in ((1,20),(13,32)):
        base, size = directory(index)
        if not base and not size:
            continue
        if not base or size < stride or size > stride*4096:
            raise ValueError("invalid import directory")
        for i in range(size//stride):
            fields = unpack("<"+"I"*(stride//4),offset(base+i*stride,stride))
            if not any(fields):
                break
            if index == 1:
                original, _, _, name, first = fields
                lookup = original or first
            else:
                attrs,name,_,_,lookup,_,_,_ = fields
                if attrs != 1:
                    raise ValueError("unsupported delay VA mode")
            if not name or not lookup:
                raise ValueError("missing import table")
            result.append({"library":string(name).lower(),"delayed":index==13,"symbols":thunks(lookup)})
        else:
            raise ValueError("unterminated directory")
    return arch, result

def imports(data):
    return inspect_pe(data)[1]

def inventory(folder):
    binaries = sorted((p for p in folder.iterdir() if p.suffix.lower() in (".exe",".dll")),key=lambda p:p.name.lower())
    if len(binaries)>512:
        raise ValueError("too many binaries")
    found = {}
    architectures = {}
    errors, unsupported, conflicts, observed = [], [], [], []
    for p in binaries:
        name = p.name.lower()
        if name in found:
            errors.append({"file":p.name,"error":"ambiguous case-insensitive filename"})
            continue
        found[name] = None
        if name in CONFLICT:
            conflicts.append(p.name)
        try:
            if p.is_symlink() or not p.is_file() or p.stat().st_size > MAX_FILE:
                raise ValueError("nonregular or oversized file")
            data=p.read_bytes()
            if name in REQUIRED:
                found[name]=hashlib.sha256(data).hexdigest()
            arch, entries = inspect_pe(data)
            architectures[p.name] = arch
            if name in REQUIRED and arch != "x64":
                raise ValueError("game binary must be AMD64")
            for item in entries:
                if item["library"] == "d3d11.dll":
                    observed.append({"file":p.name,"architecture":arch,**item})
                    unsupported.extend({"file":p.name,"symbol":s,"delayed":item["delayed"]} for s in item["symbols"] if arch != "x64" or s not in SUPPORTED)
        except (OSError, ValueError, struct.error) as exc:
            errors.append({"file":p.name,"error":str(exc)})
    hashes={name:{"expected":sha,"actual":found.get(name),"matches":found.get(name)==sha} for name,sha in REQUIRED.items()}
    return {"schema":1,"files_scanned":len(binaries),"hashes":hashes,
            "architectures":architectures,"d3d11_imports":observed,"unsupported_imports":unsupported,"conflicts":conflicts,
            "parse_errors":errors,"static_checks_pass":all(x["matches"] for x in hashes.values()) and bool(observed) and not (errors or unsupported or conflicts),
            "deployment_allowed":False,"limitations":["static local imports only","dynamic loads, managed P/Invoke and loader behavior unverified","no game execution"]}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("bin",type=Path)
    args=p.parse_args()
    print(json.dumps(inventory(args.bin),indent=2))
if __name__=="__main__":
    main()
