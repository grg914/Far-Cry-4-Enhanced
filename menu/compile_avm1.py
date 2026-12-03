"""Compile only original EnhancedFpsRow.as into an isolated Flash 8 movie.

The supplied MTASC and standard classes must come from a trusted toolchain.
No original game data is read or modified. The result is NOT a deployable
FEU or a working native menu. The generated AS2 class provides a static
factory; there is no automatic main entry point.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib

ROOT=Path(__file__).resolve().parent
SOURCE=ROOT/"EnhancedFpsRow.as"
LIMIT=1024*1024
CLASS_NAME="FC4EnhancedFpsRow"
PACKAGE_SHA256="86210e92dd51790c910b36d52f5075e35624833963a91f82deb9d83d3be4d782"

def wrapped_source(source):
    signature="function FC4CreateFpsRowController(host, rowId) {"
    if source.count(signature)!=1 or not source.rstrip().endswith("}"):
        raise ValueError("unexpected controller source")
    # MTASC expects a class matching the filename. Keep the single controller
    # implementation shared with the Node fixture, including closures.
    return ("class "+CLASS_NAME+" {\n"+
            source.replace(signature,"static "+signature,1)+"\n}\n")

def normalize(raw):
    if not 13<=len(raw)<=LIMIT or raw[3]!=8:
        raise ValueError("expected bounded SWF v8")
    size=struct.unpack_from("<I",raw,4)[0]
    if not 13<=size<=LIMIT:raise ValueError("invalid SWF size")
    if raw[:3]==b"CWS":
        decoder=zlib.decompressobj()
        payload=decoder.decompress(raw[8:],size-8+1)
        if len(payload)!=size-8 or not decoder.eof or decoder.unused_data or decoder.unconsumed_tail:
            raise ValueError("invalid compressed SWF")
        raw=b"FWS"+raw[3:8]+payload
    if raw[:3]!=b"FWS" or len(raw)!=size:raise ValueError("invalid SWF length")
    return raw

def inspect(raw):
    raw=normalize(raw)
    bits=raw[8]>>3
    if not bits:raise ValueError("invalid RECT")
    pos=8+(5+4*bits+7)//8+4
    counts={}
    action_tags=[]
    def tags(pos,end,depth=0):
        if depth>32:raise ValueError("sprite nesting")
        while pos<end:
            if pos+2>end:raise ValueError("short tag")
            head=struct.unpack_from("<H",raw,pos)[0];pos+=2
            kind,length=head>>6,head&63
            if length==63:
                if pos+4>end:raise ValueError("short extended tag")
                length=struct.unpack_from("<I",raw,pos)[0];pos+=4
            stop=pos+length
            if stop>end:raise ValueError("tag bounds")
            counts[kind]=counts.get(kind,0)+1
            if sum(counts.values())>10000:raise ValueError("tag limit")
            if kind==0:
                if length or stop!=end:raise ValueError("invalid End")
                return
            if kind in (57,71,72,82):raise ValueError("external assets or AVM2 not allowed")
            if kind==69:
                if length!=4 or struct.unpack_from("<I",raw,pos)[0]&8:
                    raise ValueError("AVM2 or invalid FileAttributes")
            if kind==39:
                if length<4:raise ValueError("short sprite")
                tags(pos+4,stop,depth+1)
            if kind in (12,59):
                if length<=(2 if kind==59 else 0):raise ValueError("empty action tag")
                action_tags.append(raw[pos+(2 if kind==59 else 0):stop])
            pos=stop
        raise ValueError("missing End")
    tags(pos,len(raw))
    if not counts.get(59):raise ValueError("missing AVM1 class initialization")
    # String presence is only a sanity check, not AVM1 semantic validation.
    required=(CLASS_NAME,"FC4CreateFpsRowController","bindFocusedWidget","setValueChangeFunction","sLocCurrentValues")
    if any(not any(word.encode("ascii")+b"\0" in tag for tag in action_tags) for word in required):
        raise ValueError("expected controller symbols absent")
    return raw,{"version":8,"tags":counts,"class_init_tags":counts[59],
                "symbol_sanity_check":True,"execution_verified":False,
                "native_binding_verified":False,"deployable":False}

def digest(raw):return hashlib.sha256(raw).hexdigest()

def compile_controller(compiler, classpaths, output):
    if output.exists():raise ValueError("output directory already exists")
    compiler=compiler.resolve(strict=True)
    classpaths=[p.resolve(strict=True) for p in classpaths]
    source=SOURCE.read_bytes()
    wrapper=wrapped_source(source.decode("utf-8")).encode("utf-8")
    builds=[]
    with tempfile.TemporaryDirectory(prefix="fc4-avm1-") as tmp:
        p=Path(tmp)
        cls=p/(CLASS_NAME+".as");cls.write_bytes(wrapper)
        for i in range(2):
            swf=p/("result"+str(i)+".swf")
            args=[str(compiler),"-version","8","-header","1:1:12","-swf",str(swf)]
            for cp in classpaths:args+=["-cp",str(cp)]
            args += [str(cls)]
            subprocess.run(args,cwd=p,check=True,timeout=60)
            with swf.open("rb") as f:raw=f.read(LIMIT+1)
            builds.append(inspect(raw))
        if builds[0][0]!=builds[1][0]:raise ValueError("non-reproducible normalized SWF")
    swf,metadata=builds[0]
    report={**metadata,"source_sha256":digest(source),"wrapper_sha256":digest(wrapper),
            "compiler_sha256":digest(compiler.read_bytes()),"normalized_swf_sha256":digest(swf),
            "normalized_swf_bytes":len(swf),"repeat_build_identical":True,
            "scope":"isolated original source class; no automatic main or game data"}
    output.mkdir(parents=False,exist_ok=False)
    (output/"FC4EnhancedFpsRow.swf").write_bytes(swf)
    (output/"build-report.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    return report

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--compiler",required=True,type=Path)
    p.add_argument("--classpath",action="append",required=True,type=Path)
    p.add_argument("--output",required=True,type=Path)
    a=p.parse_args()
    try:
        print(json.dumps(compile_controller(a.compiler,a.classpath,a.output),indent=2))
    except (OSError,ValueError,zlib.error,subprocess.SubprocessError) as e:p.error(str(e))
if __name__=="__main__":main()
