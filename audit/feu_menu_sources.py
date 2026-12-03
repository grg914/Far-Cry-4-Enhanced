"""Read only the known FC4 front-end resource candidates from FAT2 v9.
FEU normalization is local for decompilation; no patched movie or game binding.
"""
import argparse
import collections
import ctypes
import ctypes.util
import hashlib
import json
from pathlib import Path
import re
import struct
import zipfile

MAX_MOVIE=16*1024*1024
MAX_ENTRIES=200000
MAX_TAGS=100000
MAX_BUNDLE=64*1024*1024
MAX_MANIFEST=128*1024
# Paths from Open-Source-Modding/FarCry4-File-Lists common.filelist and
# patch.filelist; these are candidate names, not verified menu callbacks.
TARGETS=(
    r"ui\mainmenu\xfl\mainmenu\m_mainmenu_asset.feu",
    r"ui\mainmenu\xfl\mainmenu\m_mainmenu_code.feu",
    r"ui\mainmenu\xfl\mainroot\m_mainroot_assets.feu",
    r"ui\mainmenu\xfl\mainroot\m_mainroot_code.feu",
    r"ui\singleplayer\menu\gameplaymenu\m_gameplaymenu_assets.feu",
    r"ui\singleplayer\menu\gameplaymenu\m_gameplaymenu_code.feu",
    r"ui\singleplayer\menu\pauseroot\m_pauseroot_assets.feu",
    r"ui\singleplayer\menu\systemicmenu\m_systemicmenu_assets.feu",
    r"ui\singleplayer\menu\systemicmenu\m_systemicmenu_code.feu",
    r"ui\template\menu\m_menutemplate_assets.feu",
    r"ui\template\menu\m_menutemplate_code.feu",
)
TERMS=re.compile(rb"option|setting|graphics|video|display|pause|sensitivity|fov|externalinterface|fscommand|native|callback",re.I)

def name_key(path):
    """CRC-64/ISO reflected polynomial, initial zero, no xor-out.
    Known ASCII FC4 filelist paths use backslashes and lower case.
    """
    value=0
    for byte in path.replace("/", "\\").lower().encode("ascii"):
        value ^= byte
        for _ in range(8):
            value=(value >> 1) ^ (0xd800000000000000 if value & 1 else 0)
    return f"{value:016x}"

def normalize_feu(raw):
    if not 13 <= len(raw) <= MAX_MOVIE or raw[:3] not in (b"UEF",b"FWS"):
        raise ValueError("unsupported FEU/SWF signature or size")
    if raw[3]!=8 or struct.unpack_from("<I",raw,4)[0]!=len(raw):
        raise ValueError("unsupported FEU version or declared length")
    return b"FWS"+raw[3:]

def inspect_movie(raw):
    swf=normalize_feu(raw)
    bits=swf[8] >> 3
    if not bits:
        raise ValueError("invalid RECT")
    start=8+(5+4*bits+7)//8+4
    if start>len(swf):
        raise ValueError("truncated frame header")
    counts=collections.Counter()
    hits=[]
    seen=set()
    truncated=False

    def tags(pos,end,depth):
        nonlocal truncated
        if depth>32:
            raise ValueError("sprite nesting limit")
        while pos<end:
            if pos+2>end:
                raise ValueError("truncated tag")
            header=struct.unpack_from("<H",swf,pos)[0]
            pos+=2
            kind,size=header>>6,header&63
            if size==63:
                if pos+4>end:
                    raise ValueError("truncated extended tag")
                size=struct.unpack_from("<I",swf,pos)[0]
                pos+=4
            stop=pos+size
            if stop>end:
                raise ValueError("tag outside movie")
            counts[kind]+=1
            if sum(counts.values())>MAX_TAGS:
                raise ValueError("tag count limit")
            if kind==0:
                if size or stop!=end:
                    raise ValueError("invalid End tag")
                return
            if kind==39: # DefineSprite: id, frame count, nested tags.
                if size<4:
                    raise ValueError("truncated sprite")
                tags(pos+4,stop,depth+1)
            if kind in (12,59,82): # action tags only, not arbitrary image bytes
                for m in re.finditer(rb"[\x20-\x7e]{3,256}",swf[pos:stop]):
                    if not TERMS.search(m.group()):
                        continue
                    key=(kind,m.group())
                    if key in seen:
                        continue
                    if len(hits)>=256:
                        truncated=True
                        break
                    seen.add(key)
                    hits.append({"tag":kind,"offset":pos+m.start(),
                                 "text":m.group().decode("ascii")})
            pos=stop
        raise ValueError("missing End tag")

    tags(start,len(swf),0)
    return swf,{"version":swf[3],"tags":dict(sorted(counts.items())),
                "action_string_candidates":hits,"strings_truncated":truncated,
                "binding_verified":False}

def fat_rows(fat,dat_size,keys,raw_only=False):
    if len(fat)<32:
        raise ValueError("truncated FAT")
    sig,version,platform,subentries,subs,n=struct.unpack_from("<6I",fat)
    if (sig,version,subentries,subs)!=(0x46415432,9,0,0) or n>MAX_ENTRIES or len(fat)!=32+20*n or fat[-8:]!=bytes(8):
        raise ValueError("unsupported FAT2 v9 layout")
    rows={}
    for a,h,x,o,z in struct.iter_unpack("<5I",fat[24:-8]):
        key=f"{a:08x}{h:08x}"
        if key not in keys:
            continue
        off=(o<<2)|(z>>30)
        length=z&0x3fffffff
        if key in rows or off+length>dat_size or not 0<length<=MAX_MOVIE:
            raise ValueError("invalid target FAT record "+key)
        if not raw_only and (x&3 not in (0,1) or (x&3 and not 0<x>>2<=MAX_MOVIE)):
            raise ValueError("unsupported target compression "+key)
        rows[key]=(off,length,x)
    return rows

def system_lzo():
    """Use installed liblzo2 only, never execute a bundled game binary."""
    name=ctypes.util.find_library("lzo2")
    if not name:
        raise ValueError("system liblzo2 unavailable; use unpacked FEU input")
    lib=ctypes.CDLL(name)
    decode=lib.lzo1x_decompress_safe
    decode.argtypes=[ctypes.c_void_p,ctypes.c_size_t,ctypes.c_void_p,
                     ctypes.POINTER(ctypes.c_size_t),ctypes.c_void_p]
    decode.restype=ctypes.c_int
    def unpack(raw,size):
        dest=ctypes.create_string_buffer(size)
        written=ctypes.c_size_t(size)
        if decode(raw,len(raw),dest,ctypes.byref(written),None) or written.value!=size:
            raise ValueError("LZO decompression failed")
        return dest.raw
    return unpack

def collect(root,unpacked=False,decode=None):
    """Both common and patch variants are retained; no overlay precedence assumed."""
    targets={name_key(p):p for p in TARGETS}
    if len(targets)!=len(TARGETS):
        raise ValueError("target CRC collision")
    records=[]
    movies={}
    def add(archive,key,raw):
        swf,report=inspect_movie(raw)
        name=archive+"_"+key+".swf"
        records.append({"archive":archive,"key":key,"path":targets[key],
                        "source_bytes":len(raw),"source_sha256":hashlib.sha256(raw).hexdigest(),
                        "swf_sha256":hashlib.sha256(swf).hexdigest(),"export_name":name,**report})
        movies[name]=swf
    if unpacked:
        for key,path in targets.items():
            file=root.joinpath(*path.split("\\"))
            if file.is_file():
                if file.stat().st_size>MAX_MOVIE:
                    raise ValueError("oversized unpacked movie")
                add("unpacked",key,file.read_bytes())
    else:
        for archive in ("common","patch"):
            fat=root/(archive+".fat")
            dat=root/(archive+".dat")
            if not fat.is_file() or not dat.is_file():
                raise ValueError("missing archive pair "+archive)
            if fat.stat().st_size>32+20*MAX_ENTRIES:
                raise ValueError("oversized FAT")
            rows=fat_rows(fat.read_bytes(),dat.stat().st_size,targets)
            with dat.open("rb") as stream:
                for key,(off,length,x) in sorted(rows.items()):
                    stream.seek(off)
                    raw=stream.read(length)
                    if len(raw)!=length:
                        raise ValueError("short DAT read")
                    if x&3:
                        if decode is None:
                            decode=system_lzo()
                        raw=decode(raw,x>>2)
                        if len(raw)!=x>>2:
                            raise ValueError("decoded length mismatch")
                    add(archive,key,raw)
    present={r["key"] for r in records}
    return {"schema":1,"binding_verified":False,
            "missing_keys":sorted(set(targets)-present),"movies":records},movies

def export_raw_bundle(root,output,unpacked=False):
    """Small private bundle of exact on-disk records; no LZO dependency.
    Never parses/executes game movies, never writes to game data.
    """
    targets={name_key(p):p for p in TARGETS}
    manifest={"schema":1,"kind":"fc4-feu-raw-records","binding_verified":False,
              "archives":{},"records":[]}
    total=0
    root=Path(root);output=Path(output)
    if not unpacked and not (root/"common.fat").is_file() and (root/"data_win32"/"common.fat").is_file():
        root=root/"data_win32"
    # Exclusive creation before writing; remove only our incomplete output.
    with output.open("xb") as f:
        try:
            with zipfile.ZipFile(f,"w",compression=zipfile.ZIP_DEFLATED) as z:
                def add(archive,key,offset,flags,raw):
                    nonlocal total
                    if not 0<len(raw)<=MAX_MOVIE or total+len(raw)>MAX_BUNDLE:
                        raise ValueError("raw bundle size limit")
                    total+=len(raw)
                    member="records/"+archive+"_"+key+".bin"
                    row={"archive":archive,"key":key,"path":targets[key],
                         "offset":offset,"flags":flags,"compression":flags&3,
                         "decoded_size_hint":flags>>2 if flags&3 else len(raw),
                         "stored_bytes":len(raw),"stored_sha256":hashlib.sha256(raw).hexdigest(),
                         "stored_prefix_hex":raw[:8].hex(),"member":member}
                    z.writestr(member,raw)
                    manifest["records"].append(row)
                if unpacked:
                    for key,path in targets.items():
                        file=root.joinpath(*path.split("\\"))
                        if file.is_file():
                            with file.open("rb") as stream:raw=stream.read(MAX_MOVIE+1)
                            add("unpacked",key,0,0,raw)
                else:
                    for archive in ("common","patch"):
                        fat=root/(archive+".fat");dat=root/(archive+".dat")
                        with fat.open("rb") as stream:table=stream.read(33+20*MAX_ENTRIES)
                        size=dat.stat().st_size
                        rows=fat_rows(table,size,targets,raw_only=True)
                        manifest["archives"][archive]={"fat_sha256":hashlib.sha256(table).hexdigest(),
                            "fat_bytes":len(table),"dat_bytes":size,"dat_sha256_verified":False}
                        with dat.open("rb") as stream:
                            for key,(off,length,flags) in sorted(rows.items()):
                                stream.seek(off);raw=stream.read(length)
                                if len(raw)!=length:raise ValueError("short DAT read")
                                add(archive,key,off,flags,raw)
                if not manifest["records"]:raise ValueError("no target records found")
                manifest["missing_keys"]=sorted(set(targets)-{r["key"] for r in manifest["records"]})
                z.writestr("menu-records.json",json.dumps(manifest,indent=2))
        except BaseException:
            f.close();output.unlink(missing_ok=True);raise
    return manifest

def inspect_raw_bundle(source,decode=None):
    """Read a raw bundle without extracting ZIP paths or trusting its metadata."""
    targets={name_key(p):p for p in TARGETS}
    with zipfile.ZipFile(source) as z:
        infos=z.infolist()
        names={i.filename for i in infos}
        if len(names)!=len(infos) or not 2<=len(infos)<=2*len(targets)+1:
            raise ValueError("invalid bundle members")
        info=z.getinfo("menu-records.json")
        if info.file_size>MAX_MANIFEST:raise ValueError("oversized bundle manifest")
        manifest=json.loads(z.read(info))
        if manifest.get("schema")!=1 or manifest.get("kind")!="fc4-feu-raw-records":
            raise ValueError("invalid bundle manifest")
        rows=manifest["records"]
        if not isinstance(rows,list) or not 1<=len(rows)<=2*len(targets):raise ValueError("invalid records")
        used={"menu-records.json"};total=0;records=[];movies={};errors=[]
        for row in rows:
            archive,key=row["archive"],row["key"]
            if archive not in ("common","patch","unpacked") or key not in targets or row["path"]!=targets[key]:
                raise ValueError("unexpected target")
            member="records/"+archive+"_"+key+".bin"
            if row["member"]!=member or member in used:raise ValueError("duplicate or invalid member")
            used.add(member)
            info=z.getinfo(member);size=info.file_size;total+=size
            if not 0<size<=MAX_MOVIE or total>MAX_BUNDLE or row["stored_bytes"]!=size:
                raise ValueError("invalid record size")
            flags=row["flags"]
            if type(flags) is not int or not 0<=flags<=0xffffffff or row["compression"]!=(flags&3):
                raise ValueError("invalid record flags")
            raw=z.read(info)
            if hashlib.sha256(raw).hexdigest()!=row["stored_sha256"]:raise ValueError("record hash mismatch")
            try:
                if flags&3:
                    if flags&3!=1 or not 0<flags>>2<=MAX_MOVIE:raise ValueError("unsupported compression")
                    if decode is None:decode=system_lzo()
                    raw=decode(raw,flags>>2)
                    if len(raw)!=flags>>2:raise ValueError("decoded length mismatch")
                swf,details=inspect_movie(raw)
            except ValueError as e:
                errors.append({"archive":archive,"key":key,"error":str(e)})
                continue
            name=archive+"_"+key+".swf"
            records.append({"archive":archive,"key":key,"path":targets[key],"source_bytes":len(raw),
                            "source_sha256":hashlib.sha256(raw).hexdigest(),
                            "swf_sha256":hashlib.sha256(swf).hexdigest(),"export_name":name,**details})
            movies[name]=swf
        if names!=used:raise ValueError("unexpected bundle members")
    return {"schema":1,"binding_verified":False,"movies":records,"record_errors":errors,
            "missing_keys":sorted(set(targets)-{r["key"] for r in records})},movies

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("root",type=Path,help="local FAT/DAT folder or unpacked file tree")
    p.add_argument("--unpacked",action="store_true")
    mode=p.add_mutually_exclusive_group()
    mode.add_argument("--raw-bundle",action="store_true",help="export exact stored records to ZIP, no decompression or game launch")
    mode.add_argument("--bundle-input",action="store_true",help="inspect a previously exported raw ZIP")
    p.add_argument("--output",type=Path,required=True,help="new private JSON report, or ZIP with --raw-bundle")
    p.add_argument("--export-dir",type=Path,help="optional new directory for local SWF decompilation")
    a=p.parse_args()
    try:
        if a.raw_bundle:
            if a.export_dir:raise ValueError("--export-dir is not used with --raw-bundle")
            report=export_raw_bundle(a.root,a.output,a.unpacked)
            print("Stored records:",len(report["records"]),"missing keys:",len(report["missing_keys"]))
            print("Private output:",a.output)
            return
        if a.bundle_input and a.unpacked:raise ValueError("--unpacked cannot be combined with --bundle-input")
        report,movies=inspect_raw_bundle(a.root) if a.bundle_input else collect(a.root,a.unpacked)
        if not movies and not a.bundle_input:
            raise ValueError("no target movies found")
        if a.output.exists() or (a.export_dir and a.export_dir.exists()):
            raise ValueError("output already exists")
        if a.export_dir:
            a.export_dir.mkdir()
            for name,raw in movies.items():
                (a.export_dir/name).write_bytes(raw)
        with a.output.open("x",encoding="utf-8") as f:
            json.dump(report,f,indent=2)
        print("Movies:",len(movies),"missing keys:",len(report["missing_keys"]))
    except (OSError,ValueError,KeyError,TypeError,zipfile.BadZipFile) as e:
        p.error(str(e))

if __name__=="__main__":
    main()
