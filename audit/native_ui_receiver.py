"""Read-only local AMD64 PE UI receiver candidate inventory.

No game loading, disassembler, patching, code bytes in report, or ABI claim.
Search named FEU protocol anchors in ASCII/UTF-16LE, then restricted RIP-relative
LEA/MOV byte patterns. A pattern match is NOT an instruction-boundary proof.
"""
import argparse
import bisect
import hashlib
import json
import re
import struct
from pathlib import Path
from game_preflight import REQUIRED, MAX_FILE

# Observed in the original FEU, except explicitly labelled generic library clues.
ANCHORS=("DataOptions","SetSaveAction","SetResetAction","OnReceiveCurrentValues",
         "OnRequestGraphicsOptions","OnRequestAdvancedSettings","OnRequestColorSettings",
         "onValueChanged","SaveOptionData","ApplyAndSaveOptions","RequestPageChange",
         "DisplaySidePanel","DataOptionsUpdate","CSidePanel","PauseFacade",
         "DataRows","DataProvider","DataProviderAS","DataProviderCreator","DataRowsUpdate",
         "CreateList","OnHideSidePanel","OnListFocused","OnShowSelectButtonLegend",
         "Send","FSCommand2","FSCommand","Scaleform","GFx")
MAX_HITS=128
MAX_XREFS=128
RIP=re.compile(rb"[\x48-\x4f][\x8b\x8d][\x05\x0d\x15\x1d\x25\x2d\x35\x3d](?=.{4})",re.DOTALL)

def pe_layout(data):
    def u(fmt,off):
        if off<0 or off+struct.calcsize(fmt)>len(data):raise ValueError("truncated PE")
        return struct.unpack_from(fmt,data,off)
    if data[:2]!=b"MZ":raise ValueError("not MZ")
    pe,=u("<I",0x3c)
    if data[pe:pe+4]!=b"PE\0\0":raise ValueError("not PE")
    machine,n,_,_,_,opt_size,_=u("<HHIIIHH",pe+4)
    opt=pe+24;magic,=u("<H",opt)
    if machine!=0x8664 or magic!=0x20b or not 1<=n<=96 or opt_size<112 or opt+opt_size+40*n>len(data):
        raise ValueError("unsupported AMD64 PE")
    dirs,=u("<I",opt+108)
    if dirs>(opt_size-112)//8:raise ValueError("invalid directories")
    image_size,=u("<I",opt+56)
    headers,=u("<I",opt+60)
    if not 0<headers<=len(data) or not image_size:raise ValueError("invalid image size")
    sections=[]
    for i in range(n):
        pos=opt+opt_size+40*i
        name=data[pos:pos+8].rstrip(b"\0").decode("ascii",errors="replace")
        vs,va,rs,raw=u("<IIII",pos+8);flags,=u("<I",pos+36)
        if va+max(vs,rs)>image_size or (rs and (raw<headers or raw+rs>len(data))):
            raise ValueError("invalid section bounds")
        if rs:sections.append({"name":name,"rva":va,"offset":raw,"size":rs,"executable":bool(flags&0x20000000)})
    for key in ("rva","offset"):
        ordered=sorted(sections,key=lambda s:s[key])
        if any(a[key]+a["size"]>b[key] for a,b in zip(ordered,ordered[1:])):
            raise ValueError("overlapping file-backed sections")
    def mapped(rva,size):
        for s in sections:
            if s["rva"]<=rva and rva+size<=s["rva"]+s["size"]:return s["offset"]+rva-s["rva"]
        raise ValueError("unmapped RVA")
    functions=[]
    if dirs>3:
        rva,size=u("<II",opt+112+3*8)
        if rva or size:
            if not rva or not size or size%12 or size>12*1_000_000:raise ValueError("invalid exception directory")
            start=mapped(rva,size)
            for begin,end,unwind in struct.iter_unpack("<III",data[start:start+size]):
                if not (0<begin<end<=image_size and 0<unwind<image_size):raise ValueError("invalid runtime function")
                functions.append((begin,end))
    functions.sort()
    # Do not assign a unique function owner if exception entries overlap.
    nonoverlap=all(a[1]<=b[0] for a,b in zip(functions,functions[1:]))
    return sections,functions if nonoverlap else [],nonoverlap

def inventory(data,all_sections=False):
    if len(data)>MAX_FILE:raise ValueError("oversized binary")
    digest=hashlib.sha256(data).hexdigest()
    sections,functions,nonoverlap=pe_layout(data)
    starts=[x[0] for x in functions]
    hits=[];targets={};truncated=[]
    scanned=[s for s in sections if all_sections or not s["executable"]]
    coverage={"scope":"all_file_backed_sections" if all_sections else "non_executable_file_backed_sections",
              "file_bytes":len(data),"mapped_file_bytes":sum(s["size"] for s in sections),
              "anchor_search_bytes":sum(s["size"] for s in scanned),
              "anchor_search_sections":[s["name"] for s in scanned]}
    for term in ANCHORS:
        for enc in ("ascii","utf-16le"):
            needle=term.encode(enc)
            count=0
            for s in scanned:
                # Raw strings in executable ranges are candidates only.
                # No unpacking or memory acquisition is performed.
                start=s["offset"];end=start+s["size"];pos=start
                while True:
                    pos=data.find(needle,pos,end)
                    if pos<0:break
                    off=pos;pos+=len(needle)
                    if count>=MAX_HITS:
                        truncated.append({"term":term,"encoding":enc});break
                    rva=s["rva"]+off-start
                    # Exact string-like boundaries are a stronger lead than
                    # a substring, but not a native registration proof.
                    width=1 if enc=="ascii" else 2
                    left=off-width;right=off+len(needle)
                    def identifier_at(index):
                        if index<start or index+width>end:return False
                        c=data[index]
                        return (width==1 or data[index+1]==0) and (65<=c<=90 or 97<=c<=122 or 48<=c<=57 or c==95)
                    terminated=right+width<=end and data[right:right+width]==bytes(width)
                    row={"term":term,"encoding":enc,"rva":rva,"section":s["name"],
                         "nul_terminated":terminated,"identifier_boundary":not identifier_at(left) and not identifier_at(right),
                         "in_executable_section":s["executable"],"references":[]}
                    hits.append(row);targets.setdefault(rva,[]).append(row);count+=1
                if count>=MAX_HITS:break
    if targets:
        for s in sections:
            if not s["executable"]:continue
            start=s["offset"];end=start+s["size"]
            for m in RIP.finditer(data,start,end):
                off=m.start()
                if off+7>end:continue
                rva=s["rva"]+off-start
                disp,=struct.unpack_from("<i",data,off+3)
                target=rva+7+disp
                if target not in targets:continue
                i=bisect.bisect_right(starts,rva)-1
                fn=functions[i] if i>=0 and rva+7<=functions[i][1] else None
                for row in targets[target]:
                    if len(row["references"])>=MAX_XREFS:
                        row["references_truncated"]=True;continue
                    row["references"].append({"rva":rva,"pattern":"lea" if data[off+1]==0x8d else "mov",
                        "section":s["name"],"exception_range":list(fn) if fn else None})
    # Group pattern references by PE exception range to help prioritize
    # disassembly. Do not rank generic Send/GFx alone as a verified receiver.
    groups={}
    for row in hits:
        if not row["identifier_boundary"] or not row["nul_terminated"]:continue
        for ref in row["references"]:
            if ref["exception_range"] is None:continue
            key=tuple(ref["exception_range"])
            group=groups.setdefault(key,{"exception_range":list(key),"terms":set(),"reference_rvas":set()})
            group["terms"].add(row["term"]);group["reference_rvas"].add(ref["rva"])
    grouped=[{"exception_range":g["exception_range"],"terms":sorted(g["terms"]),"reference_rvas":sorted(g["reference_rvas"])}
             for g in groups.values() if len(g["terms"])>=2]
    grouped.sort(key=lambda g:(-len(g["terms"]),g["exception_range"][0]))
    return {"schema":3,"binary_sha256":digest,"matches_known_fc64":digest==REQUIRED["fc64.dll"],
            "coverage":coverage,
            "co_reference_candidates":grouped,
            "sections":sections,"exception_ranges":len(functions),"exception_ranges_nonoverlap":nonoverlap,
            "anchors":list(ANCHORS),"hits":hits,"hit_limits_reached":truncated,
            "native_binding_verified":False,"deployment_allowed":False,
            "limitations":["case-sensitive raw substring candidates only; search scope in coverage",
                "virtual-only regions and dynamically initialized data are not scanned",
                "executable-section strings may be coincidental byte patterns",
                "RIP-relative byte patterns may be unaligned or non-instructions; indirect/hashed references not covered",
                "exception ranges do not prove callable signature or semantic role","no native ABI or callback ownership proof"]}

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("binary",type=Path)
    p.add_argument("--output",type=Path,required=True)
    p.add_argument("--all-sections",action="store_true",help="search anchors in every file-backed PE section, including executable sections")
    a=p.parse_args()
    try:
        if a.binary.name.lower()!="fc64.dll" or a.binary.is_symlink() or not a.binary.is_file():
            raise ValueError("supply original local FC64.dll")
        with a.binary.open("rb") as f:data=f.read(MAX_FILE+1)
        report=inventory(data,a.all_sections)
        with a.output.open("x",encoding="utf-8") as f:json.dump(report,f,indent=2)
        print("Candidates:",len(report["hits"]),"references:",sum(len(x["references"]) for x in report["hits"]))
        print("Private report:",a.output)
    except (OSError,ValueError,struct.error) as e:p.error(str(e))
if __name__=="__main__":main()
