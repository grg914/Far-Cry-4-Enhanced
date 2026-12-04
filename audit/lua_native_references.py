"""Exact-build read-only lookup of named original Lua resources for native API references.

A token in Lua bytecode is not an executed call or an argument signature.
No scripts exported or run, no game file writes. Reports coverage explicitly.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
from viewmodel_payload_probe import ROOT, view

PINS={
    "common":("d735442e3917dc81238bc5b697510c3001e787ff18d1918c2004fef0c04cbe8a",
              "53aac0426c57d3d1887f485b3e8f510753ae8eb536203294f14dbb973f9c944a",3281,12),
    "patch":("64f00103c2c0f449c695f9201ab43788bffcd01b47b95ac15be2d97092599cc1",
             "26bf2fa473d5104cddc3789e496ac38dc27b253657e41d27fdc89901dda732c0",73052,657),
}
MAX_FILE=8*1024*1024
MAX_TOTAL=128*1024*1024
SYMBOLS=("SetPlayerFOV","GetPlayerFOV","SetPlayerNearFOV","GetPlayerNearFOV",
         "BlendAndRestoreFOV","ChangeFOV","GetLocalPlayerId","CAPI_Player",
         "RegisterGSFUiEventListener","RegisterDominoUiEventListener","UnregisterUiEventListener",
         "UILoadMovie","UIGetMovieHeight","UIGetMovieWidth","UIMovieActivateController",
         "UISendEventToPlayer","UIGetElementVariableFloat","UISetElementVariableFloat",
         "SetHudVisible")
TOKEN=re.compile(rb"(?<![A-Za-z0-9_])(?:"+b"|".join(s.encode("ascii") for s in SYMBOLS)+rb")(?![A-Za-z0-9_])")
def scan(raw):
    if raw.startswith(b"\x1bLua"):
        kind="compiled_lua"
    elif raw.lstrip().startswith((b"--",b"local ",b"function ",b"return ")):
        kind="lua_text_candidate"
    else:
        kind="unclassified"
    return {"kind":kind,"bytes":len(raw),"sha256":hashlib.sha256(raw).hexdigest(),
            "symbols":sorted({m.group().decode("ascii") for m in TOKEN.finditer(raw)})}
def read_index(raw,keys,n,dat_size):
    if len(raw)!=32+20*n or struct.unpack_from("<6I",raw)!=(0x46415432,9,769,0,0,n) or raw[-8:]!=bytes(8):
        raise ValueError("Unsupported original FAT layout")
    records={}
    for a,b,flags,o,z in struct.iter_unpack("<5I",raw[24:-8]):
        key=f"{a:08x}{b:08x}"
        if key not in keys:continue
        offset=(o<<2)|(z>>30);size=z&0x3fffffff
        if key in records or not 0<size or offset+size>dat_size:
            raise ValueError("Invalid targeted record "+key)
        records[key]=(flags,offset,size)
    return records
def collect(root):
    manifest=json.loads((ROOT/"audit/lua-native-targets.json").read_text(encoding="utf-8"))
    if manifest["schema"]!=1 or set(manifest["archives"])!=set(PINS):
        raise ValueError("Invalid Lua target manifest")
    groups={}
    for name,(fat_sha,dat_sha,n,count) in PINS.items():
        keys=manifest["archives"][name]["keys"]
        if len(keys)!=count or len(set(keys))!=count or any(not re.fullmatch(r"[0-9a-f]{16}",k) for k in keys):
            raise ValueError("Invalid target keys")
        fat=root/(name+".fat");dat=root/(name+".dat")
        if any(p.is_symlink() or not p.is_file() for p in (fat,dat)):
            raise ValueError("Missing original archive "+name)
        with fat.open("rb") as f:raw=f.read(33+20*n)
        if hashlib.sha256(raw).hexdigest()!=fat_sha:
            raise ValueError("Original FAT hash mismatch "+name)
        with dat.open("rb") as f:
            if hashlib.file_digest(f,"sha256").hexdigest()!=dat_sha:
                raise ValueError("Original DAT hash mismatch "+name)
            size=f.tell()
            f.seek(0,2);size=f.tell()
            records=read_index(raw,set(keys),n,size)
            decoded=0;total=0;omitted=[];hits=[];kinds={}
            for key,(flags,offset,length) in sorted(records.items()):
                scheme=flags&3
                expanded=(flags>>2) if scheme==1 else length
                if scheme not in (0,1) or not 0<expanded<=MAX_FILE or length>MAX_FILE or total+expanded>MAX_TOTAL:
                    omitted.append({"key":key,"reason":"unsupported_compression_or_budget"});continue
                f.seek(offset);stored=f.read(length)
                if len(stored)!=length:raise ValueError("Short original DAT read")
                content=view.lzo1x_decode(stored,expanded) if scheme==1 else stored
                item=scan(content)
                decoded+=1;total+=len(content)
                kinds[item["kind"]]=kinds.get(item["kind"],0)+1
                if item["symbols"]:hits.append({"key":key,**item})
            groups[name]={"fat_sha256":fat_sha,"dat_sha256":dat_sha,
                          "named_targets":count,"found":len(records),"decoded":decoded,
                          "decoded_bytes":total,"kinds":kinds,"missing_keys":sorted(set(keys)-records.keys()),
                          "omitted":omitted,"references":hits}
    return {"schema":1,"scope":"Named original common/patch Lua resource token references only",
            "archives":groups,"call_signatures_verified":False,"script_host_verified":False,
            "native_menu_binding_verified":False,"game_writes":False,"activation_allowed":False}
def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("data_dir",type=Path);p.add_argument("--output",required=True,type=Path)
    a=p.parse_args()
    try:
        root=a.data_dir.resolve();out=a.output.resolve()
        if out.exists() or out.is_relative_to(root.parent):
            raise ValueError("Output must be new and outside game folder")
        report=collect(root)
        with out.open("x",encoding="utf-8") as f:json.dump(report,f,indent=2);f.write("\n")
    except (OSError,ValueError) as e:p.error(str(e))
    for name,group in report["archives"].items():
        print(f"{name}: {group['decoded']}/{group['named_targets']} named resources decoded; {len(group['references'])} with references")
    print(out)
if __name__=="__main__":main()
