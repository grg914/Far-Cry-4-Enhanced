"""Local, read-only SM4.0/SM5.0 camera reflection inventory; emits metadata, never shader bytes."""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import re
import runpy
import struct
import zipfile

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("fc4_dxbc_inspector", HERE/"fc4_shader_inspect.py")
inspector = importlib.util.module_from_spec(spec)
spec.loader.exec_module(inspector)
PROVIDERS = {"CViewportShaderParameterProvider"}
EXACT = {"ProjectionMatrix", "InvProjectionMatrix", "ViewRotProjectionMatrix",
         "ViewRotProjectionMatrix_Previous"}
EXACT |= {"_"+x for x in EXACT}
# Additional names are leads only, not a claim about the engine.
MATRIX_NAME = re.compile(r"projection|viewmatrix|worldtoview|viewtoworld|cameramatrix|clipto", re.I)
MAX_ENTRY = 128*1024*1024
MAX_CORPUS_ENTRY = 512*1024*1024
MAX_ROWS = 100000

def unpack(fmt, data, offset):
    if offset < 0 or offset + struct.calcsize(fmt) > len(data):
        raise ValueError("reflection table outside chunk")
    return struct.unpack_from(fmt, data, offset)

def name(data, offset):
    if not 0 <= offset < len(data):
        raise ValueError("name offset")
    end = data.find(b"\0", offset, min(len(data), offset+257))
    if end < 0:
        raise ValueError("unterminated reflection name")
    return data[offset:end].decode("ascii")

def reflection(chunk, bindings):
    cb_count, table, _, _, version = unpack("<5I",chunk,0)
    # SM4.0 and SM5.0 vertex/pixel RDEF target identifiers. Earlier variable
    # records have six DWORDs; SM5.0 adds four DWORDs. Never guess SM5.1.
    if version not in (0xfffe0400,0xffff0400,0xfffe0500,0xffff0500) or cb_count>64:
        return []
    stride=24 if (version & 0xffff)==0x0400 else 40
    unpack(f"<{cb_count*6}I",chunk,table)
    rows=[]
    for j in range(cb_count):
        no,count,vt,bs,flags,kind=unpack("<6I",chunk,table+24*j)
        provider=name(chunk,no)
        if kind!=0 or not 0<bs<=65536 or not 0<count<=1024:
            continue
        slots=[b["slot"] for b in bindings if b["name"]==provider and b["type"]==0 and b["count"]==1 and 0<=b["slot"]<14]
        if len(slots)!=1:
            continue
        unpack(f"<{count*stride//4}I",chunk,vt)
        variables=[]
        for i in range(count):
            vn,offset,size,used,to=unpack("<5I",chunk,vt+stride*i)
            var=name(chunk,vn)
            if not MATRIX_NAME.search(var) and var not in EXACT:
                continue
            if size!=64 or offset%16 or offset+size>bs:
                continue
            cls,typ,rows_n,cols,elements,members=unpack("<6H",chunk,to)
            # D3D_SVC_MATRIX_ROWS/COLUMNS, D3D_SVT_FLOAT, one 4x4.
            if cls not in (2,3) or typ!=3 or (rows_n,cols,elements,members)!=(4,4,0,0):
                continue
            variables.append({"name":var,"offset":offset,"size":size,
                              "storage":"rows" if cls==2 else "columns","used":bool(used&2),
                              "reference_name":var in EXACT})
        if variables:
            if len({x["name"] for x in variables})!=len(variables):
                raise ValueError("duplicate matrix name")
            rows.append({"buffer":provider,"slot":slots[0],"buffer_bytes":bs,
                         "reference_provider":provider in PROVIDERS,"matrices":variables})
    return rows

def inspect_resource(data, key):
    for sh in inspector.inspect(data):
        if sh["stage"] not in ("vertex","pixel"):
            continue
        offset=int(sh["file_offset"],16)
        blob=data[offset:offset+sh["size"]]
        count=unpack("<I",blob,28)[0]
        rdefs=[]
        for i in range(count):
            co=unpack("<I",blob,32+4*i)[0]
            if blob[co:co+4]==b"RDEF":
                length=unpack("<I",blob,co+4)[0]
                rdefs.append(blob[co+8:co+8+length])
        if len(rdefs)!=1:
            continue
        for item in reflection(rdefs[0],sh["bindings"]):
            yield {"resource":key,"sha256":sh["sha256"],"stage":sh["stage"],**item}

def portable_lzo1x(raw, size, *, limit=MAX_ENTRY):
    """Bounded classic LZO1X block decoder for original FAT v9 resources.
    No native DLL required. Reject truncated, overlong and unsupported streams.
    Port of the in-memory algorithm used on the actual private UI handoffs;
    no LZO versioned zero-run extension is claimed.
    """
    if type(limit) is not int or not 0<limit<=MAX_CORPUS_ENTRY or not raw or len(raw)>limit or not 0 < size <= limit:
        raise ValueError("invalid LZO bounds")
    out=bytearray()
    i=0
    state=0
    def get():
        nonlocal i
        if i>=len(raw):raise ValueError("truncated LZO input")
        x=raw[i];i+=1
        return x
    def literal(n):
        nonlocal i
        if len(out)+n>size or i+n>len(raw):
            raise ValueError("LZO literal bounds")
        out.extend(raw[i:i+n]);i+=n
    def extend(n):
        while True:
            x=get()
            if x:return n+x
            n+=255
            if n>size:raise ValueError("LZO length bounds")
    def match(q,n):
        p=len(out)
        if not 0<=q<p or p+n>size:raise ValueError("LZO match bounds")
        span=p-q
        if n<=span:
            out.extend(out[q:q+n])
        else:
            # Reproduce overlapping backreferences without per-byte loops.
            pattern=out[q:p]
            count,tail=divmod(n,span)
            out.extend(pattern*count)
            out.extend(pattern[:tail])
    if raw[0]>17:
        n=get()-17
        literal(n);state=min(n,4)
    while i<len(raw):
        t=get();p=len(out)
        if t<16:
            if not state:
                literal((t or extend(15))+3);state=4
                continue
            next_n=t&3
            q=p-1-(t>>2)-(get()<<2)-(2048 if state==4 else 0)
            n=3 if state==4 else 2
        elif t>=64:
            next_n=t&3;q=p-1-((t>>2)&7)-(get()<<3);n=(t>>5)+1
        elif t>=32:
            n=((t&31) or extend(31))+2
            v=get()|(get()<<8);q=p-1-(v>>2);next_n=v&3
        else:
            q=p-((t&8)<<11);n=((t&7) or extend(7))+2
            v=get()|(get()<<8);q-=v>>2;next_n=v&3
            if q==p:
                if t!=17 or v!=0 or n!=3 or i!=len(raw) or p!=size:
                    raise ValueError("invalid LZO end marker or output size")
                return bytes(out)
            q-=16384
        match(q,n);literal(next_n);state=next_n
    raise ValueError("missing LZO end marker")

def fat_v9_entry_ranges(data, *, allow_subfat=False):
    """Validate complete index framing before exposing any resource entries.

    FC4 Windows v9 sub-FAT layout reference: Open-Source-Modding/Gibbed.Dunia
    4346e3b, BigFileLayoutV09.cs. Restrict this independent implementation
    to the zero-localization/zero-unknown-block layout matching the owner's
    existing fcc_main metadata. No index decryption or other platforms.
    """
    if len(data)<32:
        raise ValueError("unsupported FAT")
    sig,ver,platform,subentries,subs,n=unpack("<6I",data,0)
    root_end=24+20*n
    if (sig,ver)!=(0x46415432,9) or root_end+8>len(data):
        raise ValueError("unsupported FAT")
    if not subs and not subentries:
        if root_end+8!=len(data) or data[root_end:]!=bytes(8):
            raise ValueError("unsupported FAT")
        return [(24,root_end)]
    if not allow_subfat or platform!=769 or not subs:
        raise ValueError("unsupported FAT")
    # Bound range allocation independently of the FAT byte ceiling:
    # a malicious index could otherwise contain millions of empty blocks.
    if subs>4096:
        raise ValueError("invalid FAT subarchive layout")
    # Count words are four bytes; record lengths are twenty bytes. Check
    # aggregate length first, then every sub-index count and final total.
    if len(data)!=root_end+8+4*subs+20*subentries or data[root_end:root_end+8]!=bytes(8):
        raise ValueError("invalid FAT subarchive layout")
    ranges=[(24,root_end)]
    pos=root_end+8
    remaining=subentries
    for _ in range(subs):
        if pos+4>len(data):
            raise ValueError("invalid FAT subarchive layout")
        count,=struct.unpack_from("<I",data,pos)
        pos+=4
        end=pos+20*count
        if count>remaining or end>len(data):
            raise ValueError("invalid FAT subarchive layout")
        ranges.append((pos,end))
        remaining-=count
        pos=end
    if remaining or pos!=len(data):
        raise ValueError("invalid FAT subarchive layout")
    return ranges


def archive_resources(fat, selected=None, on_entry_error=None, *, max_entry=MAX_ENTRY, allow_subfat=False):
    if type(max_entry) is not int or not MAX_ENTRY<=max_entry<=MAX_CORPUS_ENTRY or (max_entry!=MAX_ENTRY and on_entry_error is None):
        raise ValueError("invalid corpus entry limit")
    if allow_subfat and on_entry_error is None:
        raise ValueError("subarchive inventory requires corpus recovery")
    # Only the corpus census opts into recovery. Exact identity and
    # disassembly callers retain their strict whole-archive contract.
    def reject_entry(reason):
        if on_entry_error is None:
            raise ValueError(reason)
        on_entry_error(reason)
    # Preserve the faster installed liblzo2 path. Windows or environments
    # without it can read the same original resources using stdlib only.
    try:
        decode=runpy.run_path(str(HERE/"scan_patch.py"))["decompress"]
    except OSError:
        decode=portable_lzo1x
    dat=fat.with_suffix(".dat")
    size=dat.stat().st_size
    if not 32<=fat.stat().st_size<=64*1024*1024:
        raise ValueError("FAT size limit")
    with fat.open("rb") as index:
        b=index.read(64*1024*1024+1)
    if not 32<=len(b)<=64*1024*1024:
        raise ValueError("FAT size limit")
    ranges=fat_v9_entry_ranges(b,allow_subfat=allow_subfat)
    seen=set()
    with dat.open("rb") as f:
        records=(record for start,end in ranges
                 for record in struct.iter_unpack("<5I",memoryview(b)[start:end]))
        for a,h,x,o,z in records:
            key=f"{a:08x}{h:08x}";off=(o<<2)|(z>>30);length=z&0x3fffffff
            if key in seen:
                reject_entry("duplicate FAT identity");continue
            seen.add(key)
            if off+length>size:
                reject_entry("FAT entry outside DAT");continue
            if x&3 not in (0,1):
                reject_entry("unsupported FAT entry compression");continue
            if not 0<length<=max_entry or x>>2>max_entry or (x&3 and not x>>2):
                reject_entry("oversized FAT entry; incomplete inventory");continue
            if selected is not None and key not in selected:continue
            f.seek(off);data=f.read(length)
            if len(data)!=length:
                reject_entry("truncated DAT");continue
            if x&3:
                try:
                    data=(portable_lzo1x(data,x>>2,limit=max_entry)
                          if max(length,x>>2)>MAX_ENTRY else decode(data,x>>2))
                except ValueError:
                    if on_entry_error is None:raise
                    reject_entry("resource decompression failed");continue
                if len(data)!=x>>2:
                    reject_entry("LZO decoded length mismatch");continue
            yield key,data

def archive_index_diagnostic(fat):
    """Metadata only: never guess entry stride for an unsupported index."""
    if fat.is_symlink() or not fat.is_file() or fat.with_suffix(".dat").is_symlink():
        raise ValueError("unsupported archive path")
    size=fat.stat().st_size
    dat=fat.with_suffix(".dat")
    result={"fat_bytes":size,"dat_bytes":dat.stat().st_size,"flat_v9_supported":False,
            "subfat_v9_supported":False}
    if not 24<=size<=64*1024*1024:
        return result
    with fat.open("rb") as stream:
        data=stream.read(size+1)
    if len(data)!=size:
        return result
    sig,ver,platform,subentries,subs,n=unpack("<6I",data,0)
    result.update(signature=f"{sig:08x}",version=ver,platform=platform,
                  subentries=subentries,subarchives=subs,declared_entries=n,
                  flat_expected_bytes=32+20*n,zero_footer=data[-8:]==bytes(8))
    if subs or subentries:
        result["subfat_expected_bytes"]=32+20*(n+subentries)+4*subs
    try:
        ranges=fat_v9_entry_ranges(data,allow_subfat=True)
    except ValueError:
        return result
    result["flat_v9_supported"]=not bool(subs)
    result["subfat_v9_supported"]=bool(subs)
    result["validated_index_entries"]=sum((end-start)//20 for start,end in ranges)
    large=[];total=0
    for start,end in ranges:
        for a,h,x,o,z in struct.iter_unpack("<5I",memoryview(data)[start:end]):
            stored=z&0x3fffffff;decoded=x>>2 if x&3 else stored
            if max(stored,decoded)>MAX_ENTRY:
                total+=1
                if len(large)<64:
                    large.append({"resource":f"{a:08x}{h:08x}","stored_bytes":stored,
                                  "decoded_bytes":decoded,"compression":x&3,
                                  "inside_dat":((o<<2)|(z>>30))+stored<=result["dat_bytes"]})
    result.update(large_entries=total,large_entry_examples=large)
    return result

def inventory(resources):
    result=[];scanned=0;seen=set()
    for key,data in resources:
        scanned+=1
        for row in inspect_resource(data,key):
            k=(row["resource"],row["sha256"],row["buffer"],row["slot"])
            if k in seen:
                continue
            seen.add(k);result.append(row)
            if len(result)>MAX_ROWS:
                raise ValueError("candidate inventory limit")
    result.sort(key=lambda x:(x["stage"],x["sha256"],x["buffer"],x["resource"]))
    return {"schema":1,"resources_scanned":scanned,"candidate_buffers":result,
            "runtime_usage_verified":False,"camera_semantics_verified":False,
            "activation_allowed":False,
            "limitations":"Names and reflection layout only. Stripped/unsupported shader models and other names may be absent."}

def loose_resources(paths):
    for p in paths:
        with p.open("rb") as f:
            data=f.read(MAX_ENTRY+1)
        if len(data)>MAX_ENTRY:
            raise ValueError("file exceeds limit")
        # Use a content identifier, not a user's absolute file path.
        yield hashlib.sha256(data).hexdigest(),data

# Upstream historical FC4 3DMigoto identifiers, not activation signatures.
# See docs/accelerated-integration-plan.md; original bytes never exported.
MIGOTO_TARGETS = {
    "93351bc8c3e6bac3": "depth_no_aa_vs",
    "f94492b144b195f5": "depth_aa_vs",
    "11b40b7f902ffda9": "depth_no_aa_ps",
    "da5bc632d34d55fb": "depth_msaa2_ps",
    "013367696a98ac22": "depth_msaa4_ps",
    "50344260ea3c9a9c": "crosshair_map_icons",
    "765c3e296da52533": "weapon_sight",
    "d7e9145d999432c7": "bow_sight",
    "ba19f0c9ae1d7486": "hud_laser",
    "149c09dd3792cebb": "lighting_no_aa_high",
    "b674b00500663d60": "lighting_no_aa_very_high",
    "7f6a827ab54982d8": "lighting_no_aa_soft"
}
def migoto_hash(blob):
    """3DMigoto FNV-1, initial zero (not FNV offset basis or FNV-1a)."""
    h=0
    for byte in blob:
        h=((h*0x100000001b3)^byte)&0xffffffffffffffff
    return f"{h:016x}"

def correlate_migoto(resources):
    """Single pass through locally owned shader data, unique DXBC only.
    64-bit matches are leads, not proof of runtime use or shader linkage."""
    # Small deterministic check of the exact FNV ordering and initial value.
    if migoto_hash(b"ab")!="000061000000a4b1":
        raise ValueError("3DMigoto hash self-check failed")
    seen={};matches={};scanned=0
    for key,data in resources:
        scanned+=1
        for sh in inspector.inspect(data):
            if sh["stage"] not in ("pixel","vertex"):
                continue
            sha=sh["sha256"]
            if sha in seen:
                if sha in matches:
                    matches[sha]["resource_count"]+=1
                continue
            if len(seen)>=MAX_ROWS:raise ValueError("unique shader limit")
            off=int(sh["file_offset"],16)
            short=migoto_hash(data[off:off+sh["size"]])
            seen[sha]=short
            if short in MIGOTO_TARGETS:
                matches[sha]={"fnv64":short,"sha256":sha,"role_lead":MIGOTO_TARGETS[short],
                              "stage":sh["stage"],"bytes":sh["size"],"first_resource":key,
                              "resource_count":1,"bindings":sh["bindings"]}
    counts={k:0 for k in MIGOTO_TARGETS}
    for m in matches.values():counts[m["fnv64"]]+=1
    return {"schema":1,"algorithm":"fnv1_64_zero_full_dxbc","resources_scanned":scanned,
            "unique_vertex_pixel_shaders":len(seen),
            "matches":sorted(matches.values(),key=lambda x:(x["fnv64"],x["sha256"])),
            "unmatched":sorted(k for k,v in counts.items() if not v),
            "ambiguous":sorted(k for k,v in counts.items() if v>1),
            "runtime_usage_verified":False,"activation_allowed":False}

# Exact runtime SHA256 identities from the existing v0.55 evidence.
PUBLICATION_TARGETS = {
    "130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5": "producer",
    "1f572a8b21b1d07e4afdcb038aac09162766e1dbce32e43cc519c6254d925b1d": "final_blit",
}
def publication_migoto_map(resources, targets=None):
    """Reverse lookup only the exact publication PS; no original bytes output."""
    targets=PUBLICATION_TARGETS if targets is None else targets
    matches={}; scanned=0
    for key,data in resources:
        scanned+=1
        for sh in inspector.inspect(data):
            sha=sh["sha256"]
            if sha not in targets or sh["stage"]!="pixel":continue
            if sha in matches:
                matches[sha]["resource_count"]+=1
                continue
            off=int(sh["file_offset"],16)
            matches[sha]={"sha256":sha,"role":targets[sha],
                          "fnv64":migoto_hash(data[off:off+sh["size"]]),
                          "first_resource":key,"resource_count":1}
    rows=sorted(matches.values(),key=lambda row:row["role"])
    # Refuse to produce a usable selector when the two roles collide.
    collision=len({row["fnv64"] for row in rows})!=len(rows)
    return {"schema":1,"algorithm":"fnv1_64_zero_full_dxbc",
            "resources_scanned":scanned,"matches":rows,
            "unmatched":sorted(set(targets)-set(matches)),
            "target_hash_collision":collision,
            "global_collision_check_performed":False,
            "runtime_binding_verified":False,"activation_allowed":False}

# Resource keys now confirmed by the private publication map (2026-12-03).
PUBLICATION_KEYS = {
    "d75fe2af8b9d11a1": ("final_blit", "1f572a8b21b1d07e4afdcb038aac09162766e1dbce32e43cc519c6254d925b1d", "b170347833ef0aaa"),
    "84cfe2affb993546": ("producer", "130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5", "9db7703359ce9962"),
}

def disassemble_windows(blob):
    # Official D3DDisassemble; system DLL only, no game DLL or device creation.
    import ctypes as c
    import sys
    if sys.platform!="win32":raise ValueError("D3DDisassemble requires Windows")
    dll=c.WinDLL("d3dcompiler_47.dll",winmode=0x800) # LOAD_LIBRARY_SEARCH_SYSTEM32
    fn=dll.D3DDisassemble
    fn.argtypes=[c.c_void_p,c.c_size_t,c.c_uint,c.c_char_p,c.POINTER(c.c_void_p)]
    fn.restype=c.c_long
    out=c.c_void_p();buf=c.create_string_buffer(blob)
    hr=fn(buf,len(blob),0,None,c.byref(out))
    if hr<0 or not out.value:raise ValueError("D3DDisassemble failed: "+hex(hr & 0xffffffff))
    vt=c.cast(out,c.POINTER(c.POINTER(c.c_void_p))).contents
    release=c.WINFUNCTYPE(c.c_ulong,c.c_void_p)(vt[2])
    try:
        ptr=c.WINFUNCTYPE(c.c_void_p,c.c_void_p)(vt[3])(out)
        n=c.WINFUNCTYPE(c.c_size_t,c.c_void_p)(vt[4])(out)
        if not ptr or not 0<n<=2*1024*1024:raise ValueError("disassembly size limit")
        return c.string_at(ptr,n).rstrip(b"\0").decode("utf-8",errors="replace")
    finally:
        release(out)

def publication_disassembly(resources, disassemble=disassemble_windows, keys=None):
    keys=PUBLICATION_KEYS if keys is None else keys
    rows={}
    for key,data in resources:
        if key not in keys:continue
        role,sha,fnv=keys[key]
        candidates=[sh for sh in inspector.inspect(data) if sh["sha256"]==sha and sh["stage"]=="pixel"]
        if len(candidates)!=1 or key in rows:raise ValueError("missing/ambiguous exact shader: "+role)
        sh=candidates[0];off=int(sh["file_offset"],16);blob=data[off:off+sh["size"]]
        if hashlib.sha256(blob).hexdigest()!=sha or migoto_hash(blob)!=fnv:raise ValueError("publication identity mismatch: "+role)
        rows[key]={"role":role,"resource":key,"sha256":sha,"fnv64":fnv,"bindings":sh["bindings"],"assembly":disassemble(blob)}
    if set(rows)!=set(keys):raise ValueError("missing publication resource")
    return {"schema":1,"private_original_disassembly":True,"matches":sorted(rows.values(),key=lambda row:row["role"]),
            "runtime_binding_verified":False,"activation_allowed":False}

# Exact runtime identity from CI208, resource key/FNV not yet known.
NATIVE_MSAA_SHA256="e1be180844d58da6459ac83ba031cbe6284c28eba1a70145b8eff58d9509c5e2"
NATIVE_MSAA_BYTES=788

def native_msaa_disassembly(resources, disassemble=disassemble_windows, *, target=NATIVE_MSAA_SHA256, expected_size=NATIVE_MSAA_BYTES):
    """Scan the original archive once, disassemble only the exact new PS.
    No original bytecode written; repeated identical containers counted.
    The caller must keep the returned assembly private.
    """
    import hashlib
    first=None;matches=0;scanned=0
    for key,data in resources:
        scanned+=1
        for sh in inspector.inspect(data):
            if sh["stage"]!="pixel" or sh["sha256"]!=target:continue
            off=int(sh["file_offset"],16);size=sh["size"]
            if size!=expected_size or not 0<=off<=len(data)-size:
                raise ValueError("native MSAA shader bounds mismatch")
            blob=data[off:off+size]
            if hashlib.sha256(blob).hexdigest()!=target:
                raise ValueError("native MSAA SHA256 mismatch")
            matches+=1
            if first is None:
                first={"role":"native_msaa_publication","resource":key,
                       "sha256":target,"fnv64":migoto_hash(blob),"bytes":size,
                       "bindings":sh["bindings"],"assembly":disassemble(blob)}
    if first is None:raise ValueError("exact native MSAA publication shader not found")
    return {"schema":1,"private_original_disassembly":True,"resources_scanned":scanned,
            "matching_occurrences":matches,"matches":[first],
            "runtime_binding_verified":False,"activation_allowed":False}

# Exact runtime identities, not name or filename guesses. CI291 sampled camera
# and the previously audited depth/motion/copy/compose route.
NATIVE_TEMPORAL_TARGETS = {
    "79df77a96ab80b1af5b9df89c96079a8047dea9b46cc7dd6e30848f255396586": ("camera", "vertex"),
    "9de8d342dd2c3f07d6c9d8cf8c2437f74b238374334d54bc372c8c0d7335787b": ("depth", "compute"),
    "886924cd7ab3bd22689b241ee0fc7b8548ff268a9a720a9bd8255059815579b7": ("motion_matrix", "pixel"),
    "1f572a8b21b1d07e4afdcb038aac09162766e1dbce32e43cc519c6254d925b1d": ("motion_copy", "pixel"),
    "130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5": ("compose", "pixel"),
}

def native_temporal_disassembly(resources, disassemble=disassemble_windows, targets=None):
    """One archive traversal; disassemble only exact SHA and stage matches.
    Private report contains original assembly, not DXBC binaries. Missing
    hashes are explicit, never substituted with a similar shader.
    """
    targets=NATIVE_TEMPORAL_TARGETS if targets is None else targets
    matches={};scanned=0
    for key,data in resources:
        scanned+=1
        for sh in inspector.inspect(data):
            sha=sh["sha256"]
            if sha not in targets:continue
            role,stage=targets[sha]
            off=int(sh["file_offset"],16);size=sh["size"]
            if sh["stage"]!=stage or not 32<=size<=2*1024*1024 or not 0<=off<=len(data)-size:
                raise ValueError("exact temporal shader bounds/stage mismatch: "+role)
            blob=data[off:off+size]
            if hashlib.sha256(blob).hexdigest()!=sha:
                raise ValueError("exact temporal shader identity mismatch: "+role)
            if sha in matches:
                matches[sha]["matching_occurrences"]+=1
                continue
            # Limit reflection to the already authenticated container.
            matrices=list(inspect_resource(blob,key)) if stage=="vertex" else []
            try:
                assembly=disassemble(blob)
                if not isinstance(assembly,str) or not 0<len(assembly)<=2*1024*1024:
                    raise ValueError("invalid disassembly length")
                status="ready"
            except (OSError,ValueError):
                assembly=None;status="disassembly_failed"
            matches[sha]={"role":role,"stage":stage,"resource":key,"sha256":sha,
                          "bytes":size,"matching_occurrences":1,"bindings":sh["bindings"],
                          "matrix_candidates":matrices,"status":status,"assembly":assembly}
    return {"schema":1,"scope":"private_exact_temporal_disassembly",
            "private_original_disassembly":True,"resources_scanned":scanned,
            "matches":sorted(matches.values(),key=lambda row:row["role"]),
            "unmatched":sorted(targets[sha][0] for sha in set(targets)-set(matches)),
            "runtime_binding_verified":False,"actual_raster_projection_verified":False,
            "activation_allowed":False}

# Pass118 exact live Present tail, not a guessed archive shader or role.
PRESENT_TAIL_TARGETS = {
    "9b308968c6040bf34c446d1462010b8d76c8af39305b762519aa26e314cc7ee0": ("present_tail_vs", "vertex"),
    "11fbd79683230e08de1d91c5fde7f0b85a403179b6f4dd071fc4575f759c5b86": ("present_tail_ps", "pixel"),
}

def present_tail_disassembly(resources, disassemble=disassemble_windows, targets=None):
    """Exact private JSON, compatible with previous temporal disassembly.
    Static sampling leads cannot prove live resource or writer identity.
    """
    targets=PRESENT_TAIL_TARGETS if targets is None else targets
    result=native_temporal_disassembly(resources,disassemble=disassemble,targets=targets)
    result["requested_sha256"]=sorted(targets)
    result["unmatched_sha256"]=sorted(set(targets)-{row["sha256"] for row in result["matches"]})
    result["actual_color_source_verified"]=False
    result["last_writer_verified"]=False
    for row in result["matches"]:
        if row["stage"]=="pixel" and row["assembly"]:
            try:
                row["leads"]=pixel_assembly_leads(row["assembly"])
            except ValueError:
                row["leads"]=None
    return result

def present_tail_binary_resources(paths):
    """Read explicitly supplied local PE/DXBC files without loading DLLs.
    Report only basename plus content digest, not absolute local paths.
    """
    if not 0<len(paths)<=512:
        raise ValueError("present tail binary input count limit")
    for path in paths:
        if path.is_symlink() or not path.is_file():
            raise ValueError("unsupported present tail binary path")
        for sha,data in loose_resources([path]):
            yield path.name+":"+sha,data

def rejected_vertex_targets(report_path):
    """Read the existing bounded functional-trial report; no game capture."""
    with report_path.open("rb") as f:
        raw=f.read(256*1024+1)
    if len(raw)>256*1024:
        raise ValueError("trial report size limit")
    obj=json.loads(raw)
    if not isinstance(obj,dict) or obj.get("schema")!=1 or obj.get("scope")!="private functional trial status only":
        raise ValueError("invalid functional trial report")
    logs=obj.get("logs")
    lines=logs.get("trial.ngx-trial.log") if isinstance(logs,dict) else None
    if not isinstance(lines,list) or len(lines)>128 or any(not isinstance(s,str) or len(s)>512 for s in lines):
        raise ValueError("invalid trial witness lines")
    targets={}
    for line in lines:
        m=re.fullmatch(r"rejected_vs_reason_([1-6])_sha_([0-9a-f]{64}) pid=\d+ tid=\d+ value=0x[0-9a-fA-F]{8}",line)
        if not m:
            if line.startswith("rejected_vs_reason_"):
                raise ValueError("invalid rejected vertex witness")
            continue
        sha=m.group(2)
        if sha not in targets:
            if len(targets)>=8:raise ValueError("rejected vertex identity limit")
            targets[sha]=(f"rejected_vs_{len(targets)+1}_reason_{m.group(1)}","vertex")
    if not targets:raise ValueError("no rejected vertex identities")
    return targets,hashlib.sha256(raw).hexdigest()

def rejected_vertex_disassembly(resources,targets,disassemble=disassemble_windows):
    """Reuse the exact authenticated DXBC join, never infer a similar hash."""
    result=native_temporal_disassembly(resources,disassemble=disassemble,targets=targets)
    result["scope"]="private_exact_rejected_vertex_disassembly"
    result["requested_sha256"]=sorted(targets)
    result["unmatched_sha256"]=sorted(set(targets)-{row["sha256"] for row in result["matches"]})
    return result

# Reuse the bounded active-pixel inventory, not creation-only shader lists.
# ZIP input reads only the exact active JSON member in memory, never extracts.
def read_active_pixels(path):
    limit=2_000_000
    if path.suffix.lower()==".zip":
        with zipfile.ZipFile(path) as z:
            members=[i for i in z.infolist() if i.filename=="capture.json.active.json"]
            if len(members)!=1 or members[0].file_size>limit:
                raise ValueError("missing, duplicate or oversized active report")
            with z.open(members[0]) as f:raw=f.read(limit+1)
    else:
        with path.open("rb") as f:raw=f.read(limit+1)
    if len(raw)>limit:raise ValueError("active report size limit")
    report=json.loads(raw)
    if not isinstance(report,dict) or report.get("schema")!=1:
        raise ValueError("invalid active report schema")
    rows=report.get("rows")
    if not isinstance(rows,list) or not 0<len(rows)<=256:
        raise ValueError("active pixel limit (256)")
    observed=report.get("observed_draws")
    if type(observed) is not int or not 0<observed<=100000:
        raise ValueError("invalid draw count")
    result={}
    for row in rows:
        if not isinstance(row,dict):raise ValueError("invalid active pixel")
        sha=row.get("sha256");draws=row.get("draws");first=row.get("first_ordinal");full=row.get("fullscreen_ordinal")
        if (not isinstance(sha,str) or not re.fullmatch(r"[0-9a-f]{64}",sha) or sha in result or
            any(type(x) is not int for x in (draws,first,full)) or
            not 0<draws<=observed or not 0<first<2**64 or not 0<=full<2**64):
            raise ValueError("invalid or duplicate active pixel")
        result[sha]={"draws":draws,"first_ordinal":first,"fullscreen_ordinal":full}
    if sum(x["draws"] for x in result.values())>observed:
        raise ValueError("inconsistent active draw counts")
    return result,hashlib.sha256(raw).hexdigest()


def sampling_instruction_leads(assembly):
    """Static operand leads, not actual access or permission to override."""
    if not isinstance(assembly,str) or not 0<len(assembly.encode("utf-8"))<=2*1024*1024 or "\0" in assembly:
        raise ValueError("invalid sampling assembly")
    lines=[line.split("//",1)[0].strip() for line in assembly.splitlines()]
    if not any(re.fullmatch(r"ps_[45]_0",line) for line in lines):
        raise ValueError("expected SM4/5 pixel assembly")
    pairs={};unresolved=0
    for line in lines:
        line=re.sub(r"^\d+:\s*","",line)
        if not re.match(r"(?:sample|gather4|lod)(?:[_\s(]|$)",line):
            continue
        m=re.fullmatch(r"([a-z][a-z0-9_]*)(?:\([^()]*\))*\s+(.+)",line)
        if not m:
            unresolved+=1;continue
        op=m[1].removesuffix("_indexable")
        if op not in {"sample","sample_b","sample_d","sample_l","sample_c","sample_c_lz",
                      "gather4","gather4_c","lod"}:
            unresolved+=1;continue
        args=[];start=0;stack=[];valid=True
        for i,ch in enumerate(m[2]):
            if ch in "([":
                stack.append(ch)
            elif ch in ")]":
                if not stack or stack.pop()!=("(" if ch==")" else "["):
                    valid=False;break
            elif ch=="," and not stack:
                args.append(m[2][start:i].strip());start=i+1
        args.append(m[2][start:].strip())
        if not valid or stack or len(args)<4:
            unresolved+=1;continue
        t=re.fullmatch(r"t(\d{1,3})(?:\.[xyzw]{1,4})?",args[2])
        s=re.fullmatch(r"s(\d{1,2})",args[3])
        if not t or not s or int(t[1])>=128 or int(s[1])>=16:
            unresolved+=1;continue
        key=(int(s[1]),int(t[1]),op)
        pairs[key]=pairs.get(key,0)+1
    return {"pairs":[{"sampler_slot":s,"texture_slot":t,"operation":op,"instructions":n}
                     for (s,t,op),n in sorted(pairs.items())],
            "unresolved_sampling_instructions":unresolved,
            "actual_access_verified":False,"activation_allowed":False}

def sampler_policy_leads(pairs,unresolved):
    """Conservative descriptor-level exclusion, not a runtime override allowlist."""
    groups={}
    for p in pairs:groups.setdefault(p["sampler_slot"],[]).append(p)
    result=[]
    for slot,rows in sorted(groups.items()):
        reasons=[]
        if unresolved:reasons.append("unresolved_sampling_instruction")
        if any(not p["both_descriptors_observed"] for p in rows):reasons.append("missing_bound_descriptor")
        if any((p.get("sampler") or {}).get("filter")!=0x55 for p in rows):reasons.append("not_ordinary_anisotropic")
        if any(p["operation"]!="sample" for p in rows):reasons.append("not_implicit_lod_sample")
        if any((p.get("texture") or {}).get("view_mips",0)<2 for p in rows):reasons.append("no_mip_chain_observed")
        result.append({"sampler_slot":slot,"texture_slots":sorted({p["texture_slot"] for p in rows}),
                       "descriptor_candidate":not reasons,"exclusions":reasons,
                       "material_role_verified":False,"activation_allowed":False})
    return result

def replay_sampling(report, sampling, source_sha):
    if (not isinstance(report,dict) or report.get("schema")!=1 or
        report.get("scope")!="private_active_pixel_and_static_vertex_candidates" or
        report.get("private_original_disassembly") is not True or
        not isinstance(report.get("matches"),list) or len(report["matches"])>256):
        raise ValueError("invalid private active shader report")
    if not isinstance(sampling,dict) or not re.fullmatch(r"[0-9a-f]{64}",str(sampling.get("sha256",""))) or not sampling.get("ordinal"):
        raise ValueError("missing matched runtime geometry sampling")
    sha=sampling["sha256"]
    matches=[m for m in report["matches"] if isinstance(m,dict) and m.get("sha256")==sha]
    if len(matches)!=1 or matches[0].get("status")!="ready":
        raise ValueError("exact ready pixel shader absent or ambiguous")
    assembly=matches[0].get("assembly")
    leads=sampling_instruction_leads(assembly)
    samplers={r["slot"]:r for r in sampling["samplers"]}
    textures={r["slot"]:r for r in sampling["textures"]}
    rows=[]
    for pair in leads["pairs"]:
        s=samplers.get(pair["sampler_slot"]);t=textures.get(pair["texture_slot"])
        rows.append({**pair,"sampler":s,"texture":t,"both_descriptors_observed":s is not None and t is not None})
    return {"schema":1,"scope":"archived_static_sampling_and_matched_geometry_binding_leads",
            "source_report_sha256":source_sha,"shader_sha256_reported":sha,
            "assembly_sha256":hashlib.sha256(assembly.encode("utf-8")).hexdigest(),
            "geometry_ordinal":sampling["ordinal"],"pairs":rows,
            "sampler_policy_leads":sampler_policy_leads(rows,leads["unresolved_sampling_instructions"]),
            "unresolved_sampling_instructions":leads["unresolved_sampling_instructions"],
            "actual_access_verified":False,"material_identity_verified":False,
            "exclusive_sampler_use_verified":False,"activation_allowed":False}

def read_sampling_archive(path):
    limit=32*1024*1024
    with path.open("rb") as f:raw=f.read(limit+1)
    if len(raw)>limit:raise ValueError("sampling report size limit")
    if path.suffix.lower()!=".zip":
        return json.loads(raw),hashlib.sha256(raw).hexdigest()
    import io
    with zipfile.ZipFile(io.BytesIO(raw)) as z:
        files=[i for i in z.infolist() if not i.is_dir()]
        if len(files)>32 or sum(i.file_size for i in files)>limit:
            raise ValueError("sampling archive limits")
        candidates=[]
        for i in files:
            if not i.filename.lower().endswith(".json"):continue
            with z.open(i) as f:data=f.read(limit+1)
            if len(data)>limit:raise ValueError("sampling member size limit")
            obj=json.loads(data)
            if isinstance(obj,dict) and obj.get("scope")=="private_active_pixel_and_static_vertex_candidates":
                candidates.append((obj,hashlib.sha256(data).hexdigest()))
    if len(candidates)!=1:raise ValueError("expected one private active shader report")
    return candidates[0]


def pixel_assembly_leads(assembly):
    # Declaration/operation leads only: not dataflow or RTV identity proof.
    lines=[s.split("//",1)[0].strip() for s in assembly.splitlines()]
    outputs={}
    position=False;interpolants=[]
    for line in lines:
        m=re.fullmatch(r"dcl_output o(\d+)\.([xyzw]+)",line)
        if m:outputs[int(m[1])]=m[2]
        if line.startswith("dcl_input_ps") and re.search(r",\s*position$",line):position=True
        m=re.match(r"dcl_input_ps\s+.*\bv(\d+)\.([xyzw]+)$",line)
        if m and len(m[2])>=3:interpolants.append(int(m[1]))
    # Multi-render-target and two-channel outputs prioritize manual review;
    # never discard other active matches on the basis of this heuristic.
    return {"target_masks":{str(k):v for k,v in sorted(outputs.items())},
            "multiple_targets":len(outputs)>1,
            "two_channel_targets":[k for k,v in sorted(outputs.items()) if v=="xy"],
            "position_input":position,"wide_interpolants":sorted(set(interpolants)),
            "perspective_divide_instruction":any(re.match(r"(?:rcp|div)(?:_sat)?\s",s) for s in lines),
            "sampling_instruction_leads":sampling_instruction_leads(assembly) if any(re.fullmatch(r"ps_[45]_0",s) for s in lines) else None}

def active_motion_audit(resources, active, disassemble=disassemble_windows, *, vertex_limit=4096, assembly_limit=24*1024*1024):
    """One archive pass, private PS assembly for every exact active match.
    Record static camera layout candidates separately; no inferred active VS.
    """
    if not 0<=vertex_limit<=4096 or not 0<=assembly_limit<=24*1024*1024:
        raise ValueError("invalid audit budgets")
    matches={};vertices={};scanned=0;assembly_bytes=0
    vertex_seen=set();vertex_errors=[];vertex_error_count=0;vertex_omitted=0
    for key,data in resources:
        scanned+=1
        for sh in inspector.inspect(data):
            sha=sh["sha256"];stage=sh["stage"]
            pixel=sha in active
            vertex=stage=="vertex" and any(b["name"]=="CViewportShaderParameterProvider" and
                b["type"]==0 and b["slot"]==0 and b["count"]==1 for b in sh["bindings"])
            if not pixel and not vertex:continue
            off=int(sh["file_offset"],16);size=sh["size"]
            if not 32<=size<=2*1024*1024 or not 0<=off<=len(data)-size:
                raise ValueError("active motion shader bounds")
            blob=data[off:off+size]
            if hashlib.sha256(blob).hexdigest()!=sha:raise ValueError("shader identity mismatch")
            if pixel:
                if stage!="pixel":raise ValueError("active pixel stage mismatch")
                if sha in matches:
                    matches[sha]["matching_occurrences"]+=1
                    continue
                try:
                    asm=disassemble(blob)
                    if not isinstance(asm,str) or not 0<len(asm)<=2*1024*1024:
                        raise ValueError("invalid disassembly length")
                    status="ready"
                except (OSError,ValueError):
                    asm=None;status="disassembly_failed"
                leads=pixel_assembly_leads(asm) if asm else None
                if asm is not None:
                    length=len(asm.encode("utf-8"))
                    if assembly_bytes+length>assembly_limit:
                        asm=None;status="assembly_budget_exceeded"
                    else:assembly_bytes+=length
                matches[sha]={"sha256":sha,"resource":key,"bytes":size,**active[sha],
                              "matching_occurrences":1,"bindings":sh["bindings"],
                              "status":status,"leads":leads,
                              "assembly":asm}
            if vertex and sha not in vertex_seen:
                if len(vertex_seen)>=MAX_ROWS:raise ValueError("vertex inspection identity limit")
                vertex_seen.add(sha)
                try:
                    rows=list(inspect_resource(blob,key))
                except (ValueError,struct.error) as exc:
                    vertex_error_count+=1
                    if len(vertex_errors)<64:vertex_errors.append({"sha256":sha,"resource":key,"error":type(exc).__name__})
                    continue
                for row in rows:
                    if row["buffer"]!="CViewportShaderParameterProvider" or row["slot"]!=0 or row["buffer_bytes"]!=928:continue
                    matrices={m["name"]:m for m in row["matrices"]}
                    curr=matrices.get("_ViewRotProjectionMatrix")
                    prev=matrices.get("_ViewRotProjectionMatrix_Previous")
                    if not curr or curr["offset"]!=704 or curr["storage"]!="columns" or not curr["used"]:continue
                    if len(vertices)>=vertex_limit:
                        vertex_omitted+=1;break
                    vertices[sha]={"sha256":sha,"resource":key,"bytes":size,
                                   "current_offset":704,"current_used":True,
                                   "previous_exact_layout_used":bool(prev and prev["offset"]==768 and
                                       prev["storage"]=="columns" and prev["used"]),
                                   "runtime_usage_verified":False}
                    break
    return {"schema":1,"scope":"private_active_pixel_and_static_vertex_candidates",
            "private_original_disassembly":True,"resources_scanned":scanned,
            "active_pixel_count":len(active),"matched_active_pixels":len(matches),
            "unmatched_active_pixels":sorted(set(active)-set(matches)),
            "matches":sorted(matches.values(),key=lambda x:(-x["draws"],x["sha256"])),
            "static_vertex_layout_candidates":sorted(vertices.values(),key=lambda x:x["sha256"]),
            "vertex_identities_inspected":len(vertex_seen),"vertex_reflection_error_count":vertex_error_count,
            "vertex_reflection_error_examples":vertex_errors,"vertex_candidates_omitted":vertex_omitted,
            "vertex_inventory_complete":vertex_error_count==0 and vertex_omitted==0,
            "pixel_assembly_complete":len(matches)==len(active) and all(x["status"]=="ready" for x in matches.values()),
            "writer_identity_verified":False,"all_geometry_verified":False,"activation_allowed":False}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    group=p.add_mutually_exclusive_group(required=True)
    group.add_argument("--fat",type=Path)
    group.add_argument("--dxbc",type=Path,nargs="+")
    group.add_argument("--sampling-replay",type=Path,help="Existing private active shader JSON or ZIP; no game asset rescan")
    p.add_argument("--sampling-runtime",type=Path,help="Matched runtime capture JSON for --sampling-replay")
    modes=p.add_mutually_exclusive_group()
    modes.add_argument("--publication-disassembly",action="store_true",help="Windows: private assembly of only the two confirmed publication PS")
    modes.add_argument("--native-msaa-disassembly",action="store_true",help="Windows: private assembly of the exact CI208 MSAA publication PS only")
    modes.add_argument("--publication-map",action="store_true",help="reverse map exact v0.55 publication shaders; metadata only")
    modes.add_argument("--3dmigoto-map",dest="migoto_map",action="store_true",help="map historical FC4 depth/HUD shader identifiers; metadata only")
    modes.add_argument("--native-temporal-disassembly",action="store_true",help="Windows: PRIVATE assembly of exact CI291 temporal shaders; never publish report")
    modes.add_argument("--present-tail-disassembly",action="store_true",
                       help="Windows: PRIVATE exact VS/PS Present-tail assembly from selected FAT or local binary files")
    modes.add_argument("--active-motion-audit",type=Path,metavar="REPORT_OR_ZIP",
                       help="Windows: PRIVATE disassembly of exact active pixel shaders and static camera-layout candidates")
    modes.add_argument("--rejected-vs-report",type=Path,metavar="TRIAL_REPORT_JSON",
                       help="Windows: PRIVATE exact rejected vertex disassembly from an existing functional trial")
    args=p.parse_args()
    try:
        if args.sampling_replay:
            if not args.sampling_runtime or any((args.publication_disassembly,args.native_msaa_disassembly,args.publication_map,args.migoto_map,args.native_temporal_disassembly,args.present_tail_disassembly,args.active_motion_audit,args.rejected_vs_report)):
                raise ValueError('sampling replay requires only --sampling-runtime')
            from analyze_runtime_report import analyze_surface_probe
            report,digest=read_sampling_archive(args.sampling_replay)
            surface=analyze_surface_probe(args.sampling_runtime) or {}
            print(json.dumps(replay_sampling(report,surface.get('geometry_sampling_lead'),digest),indent=2,allow_nan=False))
            return
        if args.sampling_runtime:raise ValueError('--sampling-runtime requires --sampling-replay')
        if args.present_tail_disassembly:
            resources=archive_resources(args.fat) if args.fat else present_tail_binary_resources(args.dxbc)
            print(json.dumps(present_tail_disassembly(resources),indent=2))
            return
        if args.rejected_vs_report:
            targets,source_sha=rejected_vertex_targets(args.rejected_vs_report)
            resources=archive_resources(args.fat) if args.fat else loose_resources(args.dxbc)
            result=rejected_vertex_disassembly(resources,targets)
            result["trial_report_sha256"]=source_sha
            print(json.dumps(result,indent=2))
            return
        if args.active_motion_audit:
            active,source_sha=read_active_pixels(args.active_motion_audit)
            resources=archive_resources(args.fat) if args.fat else loose_resources(args.dxbc)
            result=active_motion_audit(resources,active)
            result["active_report_sha256"]=source_sha
            print(json.dumps(result,indent=2))
            return
        if args.native_temporal_disassembly:
            resources=archive_resources(args.fat) if args.fat else loose_resources(args.dxbc)
            print(json.dumps(native_temporal_disassembly(resources),indent=2))
            return
        if args.native_msaa_disassembly:
            if not args.fat:raise ValueError('native MSAA disassembly requires --fat')
            print(json.dumps(native_msaa_disassembly(archive_resources(args.fat)),indent=2))
            return
        if args.publication_disassembly:
            if not args.fat:raise ValueError('publication disassembly requires --fat')
            print(json.dumps(publication_disassembly(archive_resources(args.fat,PUBLICATION_KEYS)),indent=2))
            return
        resources=archive_resources(args.fat) if args.fat else loose_resources(args.dxbc)
        print(json.dumps(publication_migoto_map(resources) if args.publication_map else correlate_migoto(resources) if args.migoto_map else inventory(resources),indent=2))
    except (OSError,ValueError,struct.error,zipfile.BadZipFile) as e:
        if args.sampling_replay:p.error('sampling replay failed: '+type(e).__name__)
        p.error(str(e))

if __name__=="__main__":
    main()
