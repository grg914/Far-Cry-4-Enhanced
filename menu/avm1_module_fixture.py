"""Relocate the separately compiled original class into an original test host.

Only a narrowly supported MTASC output shape is accepted. The host must
contain the named synthetic stub, not a proprietary FEU or stock class.
No file patching, generic SWF linker, native binding or game deployment.
"""
import struct
from compile_avm1 import CLASS_NAME, LIMIT, inspect, normalize, digest

STUB_MARKER=b"FC4_STUB_MUST_NOT_RUN\0"
EXPORT_NAMES={CLASS_NAME.encode("ascii"),("__Packages."+CLASS_NAME).encode("ascii")}

def tag(kind,payload):
    n=len(payload)
    return (struct.pack("<H",(kind<<6)|n) if n<63 else
            struct.pack("<HI",(kind<<6)|63,n))+payload

def records(raw,start,end):
    count=0
    while start<end:
        pos=start
        if pos+2>end:raise ValueError("short tag")
        h=struct.unpack_from("<H",raw,pos)[0];pos+=2
        kind,n=h>>6,h&63
        if n==63:
            if pos+4>end:raise ValueError("short long tag")
            n=struct.unpack_from("<I",raw,pos)[0];pos+=4
        stop=pos+n
        if stop>end:raise ValueError("tag bounds")
        count+=1
        if count>10000:raise ValueError("tag limit")
        if kind==0:
            if n or stop!=end:raise ValueError("invalid End")
            yield kind,raw[pos:stop],start,stop
            return
        yield kind,raw[pos:stop],start,stop
        start=stop
    raise ValueError("missing End")

def layout(raw):
    raw=normalize(raw)
    bits=raw[8]>>3
    if not bits:raise ValueError("bad RECT")
    start=8+(5+4*bits+7)//8+4
    if start>len(raw):raise ValueError("short header")
    return raw,start,list(records(raw,start,len(raw)))

def ident(payload):
    if len(payload)<2:raise ValueError("short character ID")
    i=struct.unpack_from("<H",payload)[0]
    if not i:raise ValueError("zero character ID")
    return i

def exports(payload):
    if len(payload)<2:raise ValueError("short export count")
    count=struct.unpack_from("<H",payload)[0];pos=2
    result=[]
    for _ in range(count):
        i=ident(payload[pos:])
        z=payload.find(b"\0",pos+2)
        if z<0 or z==pos+2:raise ValueError("invalid export name")
        result.append((i,payload[pos+2:z]));pos=z+1
    if pos!=len(payload):raise ValueError("export trailing bytes")
    return result

def index(rows,module=False):
    sprites={};initializers={};names={};export_ids=set()
    allowed={0,1,9,39,56,59} if module else {0,1,9,12,39,56,59}
    frames=0
    for row in rows:
        kind,payload,_,_=row
        if kind not in allowed:raise ValueError("unsupported compiler tag "+str(kind))
        if kind==1:
            if payload:raise ValueError("bad ShowFrame")
            frames+=1
        if kind==39:
            i=ident(payload)
            if i in sprites or len(payload)<6:raise ValueError("duplicate or short sprite")
            frame_count=struct.unpack_from("<H",payload,2)[0]
            nested=list(records(payload,4,len(payload)))
            if any(t not in (0,1) or b for t,b,_,_ in nested):
                raise ValueError("nonempty class sprite")
            if frame_count not in (0,1) or sum(t==1 for t,_,_,_ in nested)>frame_count:
                raise ValueError("unsupported sprite frame count")
            sprites[i]=row
        if kind==56:
            for i,name in exports(payload):
                if name in names or i in export_ids:raise ValueError("duplicate export")
                names[name]=i;export_ids.add(i)
        if kind==59:
            i=ident(payload)
            if i in initializers or len(payload)<=2:raise ValueError("duplicate or empty initializer")
            initializers[i]=row
    if frames!=1 or set(sprites)!=set(initializers) or set(sprites)!=export_ids:
        raise ValueError("inconsistent class registry")
    matches=[(n,i) for n,i in names.items() if n in EXPORT_NAMES]
    if len(matches)!=1:raise ValueError("missing or ambiguous controller export")
    if module and len(sprites)!=1:raise ValueError("module must contain only controller class")
    name,i=matches[0]
    # Definitions, exports, init blocks and the final frame must already
    # be validly ordered; preserve host ordering rather than rearrange it.
    if sprites[i][2]>=initializers[i][2]:raise ValueError("init before sprite")
    return name,i,sprites[i],initializers[i]

def transplant(module,host):
    module,meta=inspect(module)
    module,_,mr=layout(module)
    host,start,hr=layout(host)
    mn,mi,ms,ma=index(mr,True)
    hn,hi,hs,ha=index(hr)
    if mn!=hn:raise ValueError("controller export mismatch")
    if STUB_MARKER not in ha[1][2:] or STUB_MARKER in ma[1][2:]:
        raise ValueError("host must contain exact synthetic stub marker")
    if sum(row[1].count(STUB_MARKER) for row in hr)!=1:
        raise ValueError("ambiguous stub marker")
    # Replace only the stub sprite and its DoInitAction. The only character
    # ID in those payloads is the leading UI16. Keep existing export table,
    # other classes, timeline, and header fields except declared length.
    replace={hs[2]:tag(39,struct.pack("<H",hi)+ms[1][2:]),
             ha[2]:tag(59,struct.pack("<H",hi)+ma[1][2:])}
    body=host[8:start]+b"".join(replace.get(pos,host[pos:stop]) for _,_,pos,stop in hr)
    if len(body)+8>LIMIT:raise ValueError("merged movie exceeds limit")
    result=b"FWS\x08"+struct.pack("<I",len(body)+8)+body
    result,_=inspect(result)
    _,_,rr=layout(result)
    rn,ri,rs,ra=index(rr)
    if rn!=hn or ri!=hi or ra[1][2:]!=ma[1][2:]:raise ValueError("relocation verification failed")
    return result,{"module_sha256":digest(module),"stub_host_sha256":digest(host),
        "merged_sha256":digest(result),"source_character_id":mi,"host_character_id":hi,
        "class_export":mn.decode("ascii"),"initializer_bytes":len(ma[1])-2,
        "initializer_bytes_identical":True,"replaced_tags":2,
        "native_binding_verified":False,"deployable":False}
