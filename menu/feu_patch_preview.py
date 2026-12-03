"""Build a private, nondeployable append-only patch FAT/DAT preview.

Only the exact audited original patch pair and two independently pinned
FEU class previews are accepted by the CLI. No game installation, native
registration, execution, redistribution or original resource replacement.
Use exclusive access to private source/output directories.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import tempfile

from feu_class_preview import ORIGINALS, read_bounded

SOURCE_PINS={
    "fat":"64f00103c2c0f449c695f9201ab43788bffcd01b47b95ac15be2d97092599cc1",
    "dat":"26bf2fa473d5104cddc3789e496ac38dc27b253657e41d27fdc89901dda732c0",
}
SOURCE_COUNT=73052
SOURCE_DAT_BYTES=1914532690
CHUNK=1024*1024
MAX_ENTRIES=200000

def sha(data):
    return hashlib.sha256(data).hexdigest()

def read_index(raw,size,count):
    if not 0<count<=MAX_ENTRIES or len(raw)!=32+20*count:
        raise ValueError("unexpected FAT size")
    sig,version,platform,subentries,subs,n=struct.unpack_from("<6I",raw)
    if (sig,version,subentries,subs,n)!=(0x46415432,9,0,0,count) or raw[-8:]!=bytes(8):
        raise ValueError("unsupported FAT2 v9 layout")
    result={}
    for i,(a,h,x,o,z) in enumerate(struct.iter_unpack("<5I",raw[24:-8])):
        key=f"{a:08x}{h:08x}"
        off=(o<<2)|(z>>30);length=z&0x3fffffff
        if key in result or off+length>size:
            raise ValueError("invalid FAT record "+key)
        result[key]=(24+20*i,x,off,length)
    return result

def plan_index(fat,dat_size,previews,specs,count):
    if set(previews)!=set(specs) or not specs:
        raise ValueError("exact preview set required")
    rows=read_index(fat,dat_size,count)
    new=bytearray(fat);cursor=dat_size;appends=[]
    for key in sorted(specs):
        spec=specs[key];data=previews[key]
        if len(data)!=spec["preview_bytes"] or sha(data)!=spec["preview_sha256"] or data[:4]!=b"UEF\x08":
            raise ValueError("preview identity mismatch "+key)
        if key not in rows:raise ValueError("target missing "+key)
        pos,x,old_off,old_len=rows[key]
        if x&3!=1 or x>>2!=spec["bytes"] or not old_len:
            raise ValueError("unexpected original target encoding "+key)
        off=(cursor+15)&~15
        if off>=1<<34 or len(data)>=1<<30 or off+len(data)>1<<34:
            raise ValueError("FAT extent overflow")
        # FAT2 v9 PC uncompressed record: scheme and uncompressed size
        # both zero; compressed-size field carries actual stored length.
        struct.pack_into("<3I",new,pos+8,0,off>>2,((off&3)<<30)|len(data))
        appends.append((key,off,data))
        cursor=off+len(data)
    result=bytes(new)
    check=read_index(result,cursor,count)
    if set(check)!=set(rows):raise ValueError("index key set changed")
    for key,old in rows.items():
        if key not in specs and check[key]!=old:
            raise ValueError("unrelated record changed")
    for key,off,data in appends:
        if check[key]!=(rows[key][0],0,off,len(data)):
            raise ValueError("preview record mismatch")
    return result,appends,cursor

def verify_dat(path,original_size,original_hash,appends,expected_size):
    prefix=hashlib.sha256();full=hashlib.sha256()
    with path.open("rb") as f:
        remaining=original_size
        while remaining:
            b=f.read(min(remaining,CHUNK))
            if not b:raise ValueError("short original DAT prefix")
            prefix.update(b);full.update(b);remaining-=len(b)
        if prefix.hexdigest()!=original_hash:raise ValueError("original DAT prefix changed")
        for key,off,data in appends:
            gap=off-f.tell()
            if not 0<=gap<=15:raise ValueError("invalid append padding")
            pad=f.read(gap)
            if pad!=bytes(gap):raise ValueError("invalid append padding")
            actual=f.read(len(data))
            if actual!=data:raise ValueError("appended FEU mismatch "+key)
            full.update(pad);full.update(actual)
        if f.tell()!=expected_size or f.read(1):raise ValueError("unexpected DAT extent")
    return full.hexdigest()

def build_pair(source,output,previews,*,pins=SOURCE_PINS,specs=ORIGINALS,
               count=SOURCE_COUNT,dat_size=SOURCE_DAT_BYTES):
    source=Path(source).resolve(strict=True)
    output=Path(output).absolute()
    parent=output.parent.resolve(strict=True);output=parent/output.name
    if output.exists() or output.is_symlink():raise ValueError("output already exists")
    if output==source or source in output.parents or output in source.parents:
        raise ValueError("source and output must be separate")
    fat_path=source/"patch.fat";dat_path=source/"patch.dat"
    for p in (fat_path,dat_path):
        if p.is_symlink() or not p.is_file():raise ValueError("ordinary original file required")
    with fat_path.open("rb") as f:fat=f.read(32+20*MAX_ENTRIES+1)
    if sha(fat)!=pins["fat"] or dat_path.stat().st_size!=dat_size:
        raise ValueError("original patch identity mismatch")
    new,appends,expected_size=plan_index(fat,dat_size,previews,specs,count)
    # The original DAT is copied verbatim before the two aligned additions.
    # A failed source hash never publishes a candidate directory.
    with tempfile.TemporaryDirectory(prefix=".fc4-feu-patch-",dir=parent) as temp:
        candidate=Path(temp)/"preview";candidate.mkdir()
        dest=candidate/"patch.dat";h=hashlib.sha256()
        with dat_path.open("rb") as f,dest.open("xb") as out:
            remaining=dat_size
            while remaining:
                b=f.read(min(remaining,CHUNK))
                if not b:raise ValueError("short original DAT")
                h.update(b);out.write(b);remaining-=len(b)
            if f.read(1) or h.hexdigest()!=pins["dat"]:
                raise ValueError("original DAT identity mismatch")
            for key,off,data in appends:
                out.write(bytes(off-out.tell()));out.write(data)
            if out.tell()!=expected_size:raise ValueError("unexpected output extent")
        fat_out=candidate/"patch.fat"
        fat_out.write_bytes(new)
        if fat_out.read_bytes()!=new:raise ValueError("FAT write mismatch")
        output_hash=verify_dat(dest,dat_size,pins["dat"],appends,expected_size)
        report={"schema":1,"scope":"private offline archive preview only",
                "source_sha256":dict(pins),"output_sha256":{"fat":sha(new),"dat":output_hash},
                "original_dat_prefix_verified":True,"unrelated_fat_records_preserved":True,
                "entry_count":count,"output_dat_bytes":expected_size,
                "appended":[{"key":k,"offset":o,"bytes":len(b),"sha256":sha(b)} for k,o,b in appends],
                "native_binding_verified":False,"game_registration_verified":False,"deployable":False}
        (candidate/"preview-report.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
        if output.exists() or output.is_symlink():raise ValueError("output already exists")
        candidate.rename(output)
    return report

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("source",type=Path,help="private original patch.fat/dat directory")
    p.add_argument("output",type=Path,help="new private preview directory, outside source")
    p.add_argument("--systemic-preview",required=True,type=Path)
    p.add_argument("--mainroot-preview",required=True,type=Path)
    p.add_argument("--confirm-private",action="store_true")
    a=p.parse_args()
    if not a.confirm_private:p.error("--confirm-private required")
    try:
        previews={"aa518b5643125bbf":read_bounded(a.systemic_preview),
                  "fa01acc3ada3e8ea":read_bounded(a.mainroot_preview)}
        print(json.dumps(build_pair(a.source,a.output,previews),indent=2))
    except (OSError,ValueError,struct.error) as e:p.error(str(e))

if __name__=="__main__":main()
