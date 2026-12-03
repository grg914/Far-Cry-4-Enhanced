"""Private, compile-only class preview for two exact original FEU code movies.

No game installation, archive rebuilding, stock callbacks or native receiver.
Input must be an already decoded original UEF or its losslessly normalized
FWS export, not a compressed FAT record.
Writes only a NEW preview directory; never modifies its inputs. Not deployable.
"""
import argparse
import base64
import json
from pathlib import Path
import struct
from compile_avm1 import LIMIT, CLASS_NAME, inspect, digest
from avm1_module_fixture import tag, layout, index, exports, ident, records

ORIGINALS = {
    "aa518b5643125bbf": {
        "sha256": "e708dce57013c878651607244728e8333f2eef9cd6859e0a7b0ce3f3d578aca3",
        "bytes": 125720,
        "classes": 56,
        "frame_offset": 125716,
        "preview_sha256": "97a6aff8395d035927deb1e173f09dd76dc90d2d65b4fc0e8e6d4285887112de",
        "preview_bytes": 128356
    },
    "fa01acc3ada3e8ea": {
        "sha256": "51e469f84386f1f1bbc5dde69f6f0779621ccd263f29f0340ad81d6ae8b1612c",
        "bytes": 136559,
        "classes": 66,
        "frame_offset": 136555,
        "preview_sha256": "23a535c44dd06ba61530ae368149319d5676857de0d5c4d1452137000a8ad035",
        "preview_bytes": 139195
    }
}
MODULE_SHA256="1621ecdf2b1463a688bc520c2ff30a7f8cdbe2831852a0a3a2ca5fc1f8d04dc2"

def check_host(raw, count):
    if raw[:4]!=b"UEF\x08":raise ValueError("expected decoded original UEF8")
    swf,start,rows=layout(b"FWS"+raw[3:])
    if len(rows)!=6+3*count or [x[0] for x in rows[:4]]!=[69,249,9,12] or [x[0] for x in rows[-2:]]!=[1,0]:
        raise ValueError("unexpected original code movie layout")
    if start!=21 or struct.unpack_from("<H",raw,start-2)[0]!=1:
        raise ValueError("unexpected original frame header")
    if [len(x[1]) for x in rows[:3]]!=[4,4,3] or struct.unpack_from("<I",rows[0][1])[0]&8:
        raise ValueError("unsupported original header flags")
    if rows[-2][1] or not rows[3][1]:
        raise ValueError("invalid frame/action")
    ids=set();names=set()
    for offset in range(4,len(rows)-2,3):
        sprite,export,init=rows[offset:offset+3]
        if (sprite[0],export[0],init[0])!=(39,56,59):
            raise ValueError("unexpected class triplet")
        i=ident(sprite[1])
        if len(sprite[1])!=6 or list(records(sprite[1],4,6))!=[(0,b"",4,6)]:
            raise ValueError("unexpected class sprite")
        pairs=exports(export[1])
        if len(pairs)!=1 or pairs[0][0]!=i or ident(init[1])!=i or len(init[1])<=2:
            raise ValueError("inconsistent class triplet")
        name=pairs[0][1]
        if i in ids or name in names:raise ValueError("duplicate character or export")
        ids.add(i);names.add(name)
    if ids!=set(range(1,count+1)):raise ValueError("unexpected character registry")
    return rows,ids,names

def build_preview(raw,module,count):
    # Internal structural function also used with synthetic fixtures. Public
    # entry point below independently pins both exact source identities.
    rows,ids,names=check_host(raw,count)
    mod,_=inspect(module)
    _,_,mr=layout(mod)
    name,old,sprite,init=index(mr,True)
    if name in names or CLASS_NAME.encode("ascii") in raw:
        raise ValueError("controller name already present")
    new=count+1
    if new>65535 or new in ids:raise ValueError("character ID unavailable")
    id_bytes=struct.pack("<H",new)
    addition=(tag(39,id_bytes+sprite[1][2:])+
              tag(56,b"\x01\x00"+id_bytes+name+b"\0")+
              tag(59,id_bytes+init[1][2:]))
    at=rows[-2][2]
    result=raw[:4]+struct.pack("<I",len(raw)+len(addition))+raw[8:at]+addition+raw[at:]
    if len(result)>LIMIT:raise ValueError("preview too large")
    final,final_ids,final_names=check_host(result,count+1)
    if final_ids!=ids|{new} or final_names!=names|{name} or final[-3][1][2:]!=init[1][2:]:
        raise ValueError("preview verification failed")
    if result[8:at]!=raw[8:at] or result[at+len(addition):]!=raw[at:]:
        raise ValueError("original tag bytes changed")
    return result,{"source_sha256":digest(raw),"module_sha256":digest(mod),
        "preview_sha256":digest(result),"original_bytes":len(raw),"preview_bytes":len(result),
        "insertion_offset":at,"original_classes":count,"preview_classes":count+1,
        "module_character_id":old,"new_character_id":new,"added_tags":3,
        "original_tag_bytes_preserved":True,"initializer_bytes_identical":True,
        "class_export":name.decode("ascii"),"game_registration_verified":False,
        "native_binding_verified":False,"deployable":False}

def original_uef(raw):
    # The existing extractor changes only the UEF signature to FWS for
    # these decoded v8 movies. All other bytes must match the pinned UEF.
    if raw[:4]==b"FWS\x08":return b"UEF"+raw[3:]
    if raw[:4]==b"UEF\x08":return raw
    raise ValueError("expected decoded UEF8 or lossless FWS8 export")

def verified_preview(raw,module,key):
    raw=original_uef(raw)
    spec=ORIGINALS[key]
    if len(raw)!=spec["bytes"] or digest(raw)!=spec["sha256"]:
        raise ValueError("original UEF identity mismatch")
    if digest(module)!=MODULE_SHA256:
        raise ValueError("compiled module identity mismatch")
    result,report=build_preview(raw,module,spec["classes"])
    if report["insertion_offset"]!=spec["frame_offset"]:
        raise ValueError("original frame offset mismatch")
    if len(result)!=spec["preview_bytes"] or digest(result)!=spec["preview_sha256"]:
        raise ValueError("preview differs from independent private reference")
    report["archive_key"]=key
    report["independent_reference_match"]=True
    return result,report

def read_bounded(path):
    with path.open("rb") as f:data=f.read(LIMIT+1)
    if len(data)>LIMIT:raise ValueError("oversized input")
    return data

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--original",type=Path)
    p.add_argument("--key",choices=sorted(ORIGINALS))
    p.add_argument("--module",required=True,type=Path)
    p.add_argument("--output",type=Path)
    p.add_argument("--module-evidence",action="store_true",
        help="print our original compiled module bytes as Base64 for private offline analysis")
    a=p.parse_args()
    try:
        module=read_bounded(a.module)
        if a.module_evidence:
            if a.original or a.output or a.key:raise ValueError("module evidence mode is separate")
            if digest(module)!=MODULE_SHA256:raise ValueError("compiled module identity mismatch")
            mod,_=inspect(module)
            _,_,mr=layout(mod)
            name,i,_,init=index(mr,True)
            print(json.dumps({"module_sha256":digest(mod),"character_id":i,
                "class_export":name.decode("ascii"),"initializer_sha256":digest(init[1][2:]),
                "original_module_base64":base64.b64encode(mod).decode("ascii")}))
            return
        if not a.original or not a.key or not a.output:
            raise ValueError("original, key and new output directory required")
        raw=read_bounded(a.original)
        result,report=verified_preview(raw,module,a.key)
        a.output.mkdir(parents=False,exist_ok=False)
        (a.output/"compile-only-preview.uef").write_bytes(result)
        (a.output/"preview-report.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
        print(json.dumps(report,indent=2))
    except (OSError,ValueError,struct.error) as e:p.error(str(e))
if __name__=="__main__":main()
