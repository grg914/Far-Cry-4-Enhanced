"""Read only the known FC4 front-end resource candidates from FAT2 v9.
FEU normalization is local for decompilation; no patched movie or game binding.
"""
import argparse
import base64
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
# Exact imports observed in original patch menu asset movies (tag 71).
WIDGET_TARGETS=(
    r"ui\common\sidepanellib.feu",
    r"ui\common\buttonlib.feu",
    r"ui\common\lib_pc.feu",
    r"ui\common\lib.feu",
)
def target_map(widget_libraries=False):
    paths=WIDGET_TARGETS if widget_libraries else TARGETS
    result={name_key(p):p for p in paths}
    if len(result)!=len(paths):raise ValueError("target CRC collision")
    return result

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
    imports=[]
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
            if kind in (57,71): # ImportAssets / ImportAssets2
                q=pos
                def string_at(q):
                    z=swf.find(b"\0",q,stop)
                    if z<0:raise ValueError("unterminated import name")
                    return swf[q:z].decode("utf-8",errors="replace"),z+1
                url,q=string_at(q)
                if kind==71:
                    if q+2>stop:raise ValueError("short ImportAssets2 flags")
                    q+=2
                if q+2>stop:raise ValueError("short import count")
                count=struct.unpack_from("<H",swf,q)[0];q+=2
                symbols=[]
                for _ in range(count):
                    if q+2>stop:raise ValueError("short import symbol")
                    ident=struct.unpack_from("<H",swf,q)[0]
                    name,q=string_at(q+2)
                    symbols.append({"id":ident,"name":name})
                if q!=stop:raise ValueError("trailing import bytes")
                imports.append({"tag":kind,"offset":pos,"url":url,"symbols":symbols})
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
                "imports":imports,
                "action_string_candidates":hits,"strings_truncated":truncated,
                "binding_verified":False}

def inspect_avm1(raw):
    """Bounded static AVM1 class/method index. No VM or native callback execution.
    Only DoInitAction + ExportAssets are indexed; other actions are not inferred.
    Anonymous member names are syntactic candidates, not resolved stack values.
    """
    swf=normalize_feu(raw)
    start=8+(5+4*(swf[8]>>3)+7)//8+4
    exports={};blocks=[];budget=MAX_TAGS
    def u16(pos,end):
        if pos+2>end:raise ValueError("short u16")
        return struct.unpack_from("<H",swf,pos)[0]
    def cstr(pos,end):
        stop=swf.find(b"\0",pos,end)
        if stop<0:raise ValueError("unterminated AVM1 string")
        return swf[pos:stop].decode("utf-8",errors="replace"),stop+1
    def tags(pos,end,depth):
        nonlocal budget
        if depth>32:raise ValueError("tag nesting limit")
        while pos<end:
            h=u16(pos,end);pos+=2;kind,size=h>>6,h&63
            if size==63:
                if pos+4>end:raise ValueError("short tag length")
                size=struct.unpack_from("<I",swf,pos)[0];pos+=4
            stop=pos+size
            budget-=1
            if budget<0 or stop>end:raise ValueError("tag bounds/budget")
            if kind==0:
                if size or stop!=end:raise ValueError("invalid End tag")
                return
            if kind==39:
                if size<4:raise ValueError("short sprite")
                tags(pos+4,stop,depth+1)
            elif kind==56:
                n=u16(pos,stop);q=pos+2
                for _ in range(n):
                    ident=u16(q,stop);name,q=cstr(q+2,stop)
                    if ident in exports and exports[ident]!=name:raise ValueError("ambiguous export")
                    exports[ident]=name
                if q!=stop:raise ValueError("trailing export bytes")
            elif kind==59:
                ident=u16(pos,stop)
                blocks.append((ident,pos,stop))
            pos=stop
        raise ValueError("missing End tag")
    tags(start,len(swf),0)
    remaining=500000
    def actions(pos,end,pool,depth):
        nonlocal remaining
        if depth>32:raise ValueError("action nesting limit")
        rows=[]
        while pos<end:
            off=pos;op=swf[pos];pos+=1
            remaining-=1
            if remaining<0:raise ValueError("action budget")
            if op==0:break
            size=u16(pos,end) if op>=128 else 0
            if op>=128:pos+=2
            stop=pos+size
            if stop>end:raise ValueError("action bounds")
            row={"offset":off,"op":op}
            if op==0x88:
                n=u16(pos,stop);q=pos+2;pool=[]
                for _ in range(n):
                    value,q=cstr(q,stop);pool.append(value)
                if q!=stop:raise ValueError("constant pool size")
            elif op==0x96:
                q=pos;values=[];operands=[]
                while q<stop:
                    kind=swf[q];q+=1
                    if kind==0:
                        value,q=cstr(q,stop);values.append(value);operands.append({"string":value})
                    elif kind in (8,9):
                        if kind==8:
                            if q>=stop:raise ValueError("short pool index")
                            index=swf[q];q+=1
                        else:index=u16(q,stop);q+=2
                        if index>=len(pool):raise ValueError("invalid pool index")
                        values.append(pool[index]);operands.append({"string":pool[index],"pool_index":index})
                    elif kind in (1,2,3,4,5,6,7):
                        width={1:4,2:0,3:0,4:1,5:1,6:8,7:4}[kind]
                        if q+width>stop:raise ValueError("short push")
                        if kind==7:operands.append({"integer":struct.unpack_from("<i",swf,q)[0]})
                        elif kind==4:operands.append({"register":swf[q]})
                        elif kind==5:operands.append({"boolean":bool(swf[q])})
                        elif kind==6:
                            # AVM1 double uses swapped 32-bit words; preserve bits, not guessed values.
                            value=struct.unpack("<d",swf[q+4:q+8]+swf[q:q+4])[0]
                            operands.append({"double_integer":int(value)} if value.is_integer() and abs(value)<=0x7fffffff
                                            else {"double_bits":swf[q:q+8].hex()})
                        else:operands.append({"type":kind})
                        q+=width
                    else:raise ValueError("unknown push type")
                row["strings"]=values;row["operands"]=operands
            elif op in (0x99,0x9d):
                if size!=2:raise ValueError("invalid branch size")
                row["branch_target"]=stop+struct.unpack_from("<h",swf,pos)[0]
            elif op in (0x8e,0x9b):
                name,q=cstr(pos,stop);n=u16(q,stop);q+=2
                if op==0x8e:q+=3 # register count and flags
                args=[]
                for _ in range(n):
                    if op==0x8e:q+=1
                    arg,q=cstr(q,stop);args.append(arg)
                count=u16(q,stop);q+=2;body_end=q+count
                if body_end>end or stop not in (q,body_end):raise ValueError("function body bounds")
                body=actions(q,body_end,pool,depth+1)
                row["function"]={"name":name,"args":args,"body_offset":q,"body_bytes":count,
                    "body_sha256":hashlib.sha256(swf[q:body_end]).hexdigest(),
                    "references":sorted({v for item in body for v in item.get("strings",[])})[:256],
                    "fscommand2_sites":dispatch_sites(body),
                    "member_access_candidates":member_sites(body),
                    "branch_targets_valid":all(item["branch_target"] in {r["offset"] for r in body}|{body_end,body_end-1}
                                               for item in body if "branch_target" in item)}
                stop=body_end
            rows.append(row);pos=stop
        return rows
    def dispatch_sites(rows):
        """Recognize immediate Push(command, count) before FSCommand2.
        Preserve operand order; do not infer VM stack values or host ABI.
        """
        sites=[]
        for i,row in enumerate(rows):
            if row["op"]!=0x2d:continue
            operands=rows[i-1].get("operands",[]) if i else []
            command=operands[-2].get("string") if len(operands)>=2 else None
            count=operands[-1].get("integer",operands[-1].get("double_integer")) if operands else None
            sites.append({"offset":row["offset"],"immediate_command_candidate":command,
                          "immediate_count_candidate":count,"preceding_push":operands,
                          "native_binding_verified":False})
        return sites
    def member_sites(rows):
        """Immediate literal member/method operand, not stack or type inference."""
        sites=[]
        for i,row in enumerate(rows):
            if row["op"] not in (0x4e,0x52,0x53) or not i:continue
            operands=rows[i-1].get("operands",[])
            if not operands or "string" not in operands[-1]:continue
            sites.append({"offset":row["offset"],"operation":{0x4e:"get_member",0x52:"call_method",0x53:"new_method"}[row["op"]],
                          "literal_member":operands[-1]["string"]})
            if len(sites)>=2048:break
        return sites
    result=[];errors=[]
    for ident,pos,stop in blocks:
        try:
            rows=actions(pos+2,stop,[],0)
            methods=[]
            for i,row in enumerate(rows):
                if "function" not in row:continue
                f=dict(row["function"])
                f["action_offset"]=row["offset"]
                f["member_name_candidate"]=None
                if not f["name"] and i+1<len(rows) and rows[i+1]["op"]==0x4f:
                    preceding=[v for prior in rows[max(0,i-3):i] for v in prior.get("strings",[])]
                    if preceding:f["member_name_candidate"]=preceding[-1]
                methods.append(f)
            result.append({"sprite_id":ident,"export":exports.get(ident),"tag_offset":pos,
                "tag_bytes":stop-pos,"action_bytes_sha256":hashlib.sha256(swf[pos+2:stop]).hexdigest(),
                "top_level_references":sorted({v for item in rows for v in item.get("strings",[])})[:256],
                "top_level_member_access_candidates":member_sites(rows),
                "methods":methods})
        except ValueError as e:
            errors.append({"sprite_id":ident,"tag_offset":pos,"error":str(e)})
    return {"binding_verified":False,"exports":[{"id":i,"name":n} for i,n in sorted(exports.items())],
            "classes":result,"action_errors":errors}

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

def collect(root,unpacked=False,decode=None,widget_libraries=False):
    """Both common and patch variants are retained; no overlay precedence assumed."""
    targets=target_map(widget_libraries)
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

def export_raw_bundle(root,output,unpacked=False,widget_libraries=False):
    """Small private bundle of exact on-disk records; no LZO dependency.
    Never parses/executes game movies, never writes to game data.
    """
    targets=target_map(widget_libraries)
    manifest={"schema":1,"kind":"fc4-feu-raw-records","binding_verified":False,
              "archives":{},"records":[],"target_set":"widget_libraries" if widget_libraries else "menu"}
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

def inspect_raw_bundle(source,decode=None,widget_libraries=False):
    """Read a raw bundle without extracting ZIP paths or trusting its metadata."""
    targets=target_map(widget_libraries)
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
        if manifest.get("target_set","menu")!=("widget_libraries" if widget_libraries else "menu"):
            raise ValueError("bundle target set mismatch")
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

# Named in the previously audited public file lists, not yet inspected.
UI_CONFIG_TARGETS=(
    r"ui\fire_depload.xml",
    r"ui\controls\actionmapkeyservicemapping.xml",
    r"ui\defaultusercontrols.xml",
)
def export_ui_config_text(root,output):
    """Read only selected original stored records, including compressed ones.
    Text handoff avoids a large archive or a decompressor on Windows."""
    root=Path(root);output=Path(output)
    if not (root/"common.fat").is_file() and (root/"data_win32"/"common.fat").is_file():
        root=root/"data_win32"
    targets={name_key(p):p for p in UI_CONFIG_TARGETS}
    report={"schema":1,"kind":"fc4-ui-config-stored-records","binding_verified":False,
            "archives":{},"records":[]}
    total=0
    for archive in ("common","patch"):
        fat=root/(archive+".fat");dat=root/(archive+".dat")
        with fat.open("rb") as stream:table=stream.read(33+20*MAX_ENTRIES)
        size=dat.stat().st_size
        rows=fat_rows(table,size,targets,raw_only=True)
        report["archives"][archive]={"fat_sha256":hashlib.sha256(table).hexdigest(),
                                     "dat_bytes":size,"dat_sha256_verified":False}
        with dat.open("rb") as stream:
            for key,(off,length,flags) in sorted(rows.items()):
                if length>1024*1024 or total+length>2*1024*1024:
                    raise ValueError("UI config stored-record limit")
                stream.seek(off);raw=stream.read(length)
                if len(raw)!=length:raise ValueError("short DAT read")
                total+=length
                report["records"].append({"archive":archive,"key":key,"path":targets[key],
                    "offset":off,"flags":flags,"stored_bytes":length,
                    "stored_sha256":hashlib.sha256(raw).hexdigest(),
                    "stored_base64":base64.b64encode(raw).decode("ascii")})
    if not report["records"]:raise ValueError("no UI config candidates found")
    report["missing_keys"]=sorted(set(targets)-{r["key"] for r in report["records"]})
    # Exclusive creation outside the game archives; never overwrite an output.
    with output.open("x",encoding="utf-8") as f:
        json.dump(report,f,indent=2)
    return report

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("root",type=Path,help="local FAT/DAT folder or unpacked file tree")
    p.add_argument("--unpacked",action="store_true")
    p.add_argument("--widget-libraries",action="store_true",help="select only four shared widget libraries observed in actual menu imports")
    mode=p.add_mutually_exclusive_group()
    mode.add_argument("--raw-bundle",action="store_true",help="export exact stored records to ZIP, no decompression or game launch")
    mode.add_argument("--bundle-input",action="store_true",help="inspect a previously exported raw ZIP")
    mode.add_argument("--ui-config-text",action="store_true",help="export only three named UI XML candidates as stored-record text")
    p.add_argument("--output",type=Path,required=True,help="new private JSON report, or ZIP with --raw-bundle")
    p.add_argument("--export-dir",type=Path,help="optional new directory for local SWF decompilation")
    p.add_argument("--avm1",action="store_true",help="index exported AVM1 classes and method candidates in private report")
    a=p.parse_args()
    try:
        if a.ui_config_text:
            if a.unpacked or a.widget_libraries or a.export_dir or a.avm1:raise ValueError("UI config text requires original FAT/DAT input only")
            report=export_ui_config_text(a.root,a.output)
            print("UI config records:",len(report["records"]),"Private output:",a.output)
            return
        if a.raw_bundle:
            if a.export_dir or a.avm1:raise ValueError("analysis options are not used with --raw-bundle")
            report=export_raw_bundle(a.root,a.output,a.unpacked,a.widget_libraries)
            print("Stored records:",len(report["records"]),"missing keys:",len(report["missing_keys"]))
            print("Private output:",a.output)
            return
        if a.bundle_input and a.unpacked:raise ValueError("--unpacked cannot be combined with --bundle-input")
        report,movies=inspect_raw_bundle(a.root,widget_libraries=a.widget_libraries) if a.bundle_input else collect(a.root,a.unpacked,widget_libraries=a.widget_libraries)
        if not movies and not a.bundle_input:
            raise ValueError("no target movies found")
        if a.avm1:
            for movie in report["movies"]:
                movie["avm1"]=inspect_avm1(movies[movie["export_name"]])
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
