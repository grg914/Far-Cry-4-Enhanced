"""Private, source-pinned Viewmodel FOV analysis and byte editing.
No game writes. Independent bounded reader of FCbn v2, based on the format
documented by Gibbed.Dunia2 (BinaryObjectFile, BinaryObject, StreamHelpers):
https://github.com/gibbed/Gibbed.Dunia2/tree/master/Gibbed.Dunia2.FileFormats
This restricted editor preserves backward references and rejects shared FOV
values or objects. It is not a general FCB converter.
"""
import hashlib, io, math, re, struct, zipfile
import xml.etree.ElementTree as ET

PACKAGE='Selectable Viewmodel FOV.a3'
PACKAGE_SHA='af028159790514a431dd52a7a920c53007b8f6506311430a39438e206a7039c7'
PACKAGE_SIZE=922823
INFO_SHA='5ff97252867e653a4c410b044371d4a1bcdbff212dc52b51fe5a7427256dfc90'
REPLACE_SHA='b77ce031b9e9a9e2e657f90595defd1a6986ff5840802e8eba29edf499d6ae1c'
LEVELS=tuple(range(75,121,5))
PAIRS=((0xFC33DE57,0xDCD2897C),(0xA677A77D,0x7F67FE98))
NAMES=(('CommonProperties','fNearFovDegrees'),('DriveAndShoot','fDriveAndShootNearFOVDegrees'))

def targets(package,requested,key):
    if type(requested) is not int or requested not in LEVELS:
        raise ValueError('Viewmodel FOV outside pinned choices')
    digest=lambda v:hashlib.sha256(v).hexdigest()
    if len(package)!=PACKAGE_SIZE or digest(package)!=PACKAGE_SHA:
        raise ValueError('Viewmodel package source hash mismatch')
    with zipfile.ZipFile(io.BytesIO(package)) as z:
        if sorted(z.namelist())!=sorted(('info.xml','info_replace.xml','Template FOV 90110_1887.jpg','Template FOV 90110_AK47.jpg')):
            raise ValueError('Viewmodel package layout mismatch')
        if z.getinfo('info.xml').file_size!=1599 or z.getinfo('info_replace.xml').file_size!=108925:
            raise ValueError('Viewmodel metadata length mismatch')
        info=z.read('info.xml');replace=z.read('info_replace.xml')
    if digest(info)!=INFO_SHA or digest(replace)!=REPLACE_SHA:
        raise ValueError('Viewmodel metadata hash mismatch')
    return parse_metadata(info,replace,requested,key)

def parse_metadata(info,replace,requested,key):
    # Package authentication is performed by targets(), the rebuild entrypoint.
    if type(requested) is not int or requested not in LEVELS:
        raise ValueError('Viewmodel FOV outside pinned choices')
    option=ET.fromstring(info).findall('./Options/Option')
    if len(option)!=1 or option[0].get('ID')!='WpnFOV' or tuple(int(x.get('value')) for x in option[0])!=LEVELS:
        raise ValueError('Viewmodel option mismatch')
    groups=ET.fromstring(replace).findall('Replaces')
    if len(groups)!=1:raise ValueError('Viewmodel replace layout mismatch')
    result={};fixed=0
    for r in groups[0]:
        path=r.get('RequiredFile','')
        if r.tag!='Replace' or set(r.attrib)!={'RequiredFile'} or not re.fullmatch(r'entityarchetypeslibrary\\[0-9]+\.ark\.fcb',path):
            raise ValueError('Viewmodel target path mismatch')
        k=key(path)
        if k in result or len(r)!=2:raise ValueError('Viewmodel duplicate or incomplete target')
        values=[]
        for i,o in enumerate(r):
            if o.tag!='object' or len(o)!=1 or o.attrib!={'hash':f'{PAIRS[i][0]:08X}','name':NAMES[i][0]}:
                raise ValueError('Viewmodel object mismatch')
            f=o[0]
            if f.tag!='field' or len(f) or f.get('hash')!=f'{PAIRS[i][1]:08X}' or f.get('name')!=NAMES[i][1]:
                raise ValueError('Viewmodel field mismatch')
            common={'hash','name','type'}
            if f.get('type')=='Float32' and set(f.attrib)==common and f.text=='{WpnFOV}':
                values.append((requested,False))
            elif (f.get('type')=='BinHex' and set(f.attrib)==common|{'value-Float32'}
                  and f.get('value-Float32')==str((90,100)[i]) and f.text==('0000B442','0000C842')[i]):
                values.append(((90,100)[i],True))
            else:raise ValueError('Viewmodel value mismatch')
        if values[0][1]!=values[1][1]:raise ValueError('Viewmodel mixed fixed target')
        fixed+=int(values[0][1])
        result[k]=(values[0][0],values[1][0])
    if len(result)!=240 or fixed!=3:raise ValueError('Viewmodel target cardinality mismatch')
    return result

def fcb_layout(raw):
    if len(raw)<16 or len(raw)>16*1024*1024 or raw[:8]!=b'nbCF\x02\x00\x00\x00':
        raise ValueError('FCB header')
    pos=16;nodes=[];fields=[];links=[];sizes={}
    def take(n):
        nonlocal pos
        if n<0 or pos+n>len(raw):raise ValueError('FCB bounds')
        at=pos;pos+=n;return at
    def u32():return struct.unpack_from('<I',raw,take(4))[0]
    def count():
        b=raw[take(1)]
        return (b,False) if b<254 else (u32(),b==254)
    def obj(parent=-1,depth=0):
        if depth>128:raise ValueError('FCB depth')
        cc,ref=count()
        if ref:
            if cc>=len(nodes):raise ValueError('FCB forward object reference')
            links.append((parent,cc));return
        name=u32();nf,ref=count()
        if ref or cc>len(raw) or nf>len(raw):raise ValueError('FCB count')
        ix=len(nodes);nodes.append((name,parent));seen=set()
        for _ in range(nf):
            fh=u32()
            if fh in seen:raise ValueError('FCB duplicate field')
            seen.add(fh);at=pos;length,ref=count()
            if ref:
                offset=at-length
                if offset not in sizes:raise ValueError('FCB invalid value reference')
                start,length=sizes[offset]
            else:
                start=take(length);sizes[at]=(start,length)
            fields.append((ix,name,fh,start,length,ref))
        for _ in range(cc):obj(ix,depth+1)
    obj()
    if pos!=len(raw):raise ValueError('FCB trailing bytes')
    h1,h2=struct.unpack_from('<II',raw,8)
    referenced=bool(links or any(f[-1] for f in fields))
    # Observed compact stock variant: h1 equals physical node count; the
    # exact meaning of h2 is not established. Bound it, preserve its bytes.
    if referenced:
        if h1!=len(nodes) or not 0<h2<=len(fields):raise ValueError('FCB compact header bounds')
    elif (h1,h2)!=(len(nodes)-1,len(fields)):
        raise ValueError('FCB uncompressed header counts')
    return nodes,fields,links

def edit_fcb(raw,near,drive):
    if type(near) is not int or type(drive) is not int or near not in LEVELS or drive not in LEVELS:
        raise ValueError('Viewmodel FOV outside pinned choices')
    nodes,fields,links=fcb_layout(raw);desired=dict(zip(PAIRS,(near,drive)));found={};out=bytearray(raw)
    referenced_objects={dest for _,dest in links}
    for ix,a,b,start,length,ref in fields:
        if (a,b) not in desired:continue
        if length!=4 or ref or (a,b) in found:raise ValueError('FCB ambiguous FOV field')
        if any(other[3]<start+4 and start<other[3]+other[4] for other in fields if other!=(ix,a,b,start,length,ref)):
            raise ValueError('FCB shared FOV value')
        parent=ix
        while parent!=-1:
            if parent in referenced_objects:raise ValueError('FCB shared FOV object')
            parent=nodes[parent][1]
        old=struct.unpack_from('<f',raw,start)[0]
        if not math.isfinite(old) or not 0<old<180:raise ValueError('FCB original FOV invalid')
        found[(a,b)]=start
        struct.pack_into('<f',out,start,desired[(a,b)])
    if found.keys()!=desired.keys():raise ValueError('FCB missing FOV field')
    result=bytes(out)
    if fcb_layout(result)!=(nodes,fields,links):raise ValueError('FCB structure changed')
    allowed={i for start in found.values() for i in range(start,start+4)}
    if any(a!=b and i not in allowed for i,(a,b) in enumerate(zip(raw,result))):
        raise ValueError('FCB foreign edit')
    return result

def native_overlaps(target_map,manifest,selected):
    return {source:sorted(set(target_map)&manifest['entries'][source].keys()) for source in selected}

def lzo1x_decode(raw, expected):
    """Bounded raw LZO1X reader for original Dunia stored records.
    No external DLL. Reject incomplete, oversized and trailing streams.
    Only classic LZO1X, not versioned LZO-RLE.
    """
    if type(expected) is not int or not 0<expected<=16*1024*1024 or len(raw)>16*1024*1024 or len(raw)<3:
        raise ValueError('LZO size')
    p=0;out=bytearray();state=0
    def byte():
        nonlocal p
        if p>=len(raw):raise ValueError('LZO input exhausted')
        x=raw[p];p+=1;return x
    def word():return byte() | (byte()<<8)
    def extended(base):
        n=0
        while True:
            x=byte()
            if x:return base+n+x
            n+=255
            if n>expected:raise ValueError('LZO length overflow')
    def literals(n):
        nonlocal p
        if n>expected-len(out) or p+n>len(raw):raise ValueError('LZO literal bounds')
        out.extend(raw[p:p+n]);p+=n
    def copy(distance,n):
        if distance<=0 or distance>len(out) or n>expected-len(out):raise ValueError('LZO match bounds')
        for _ in range(n):out.append(out[-distance])
    if raw[0]>17:
        n=byte()-17;literals(n);state=4 if n>=4 else n
    while True:
        t=byte()
        if t<16:
            if state==0:
                n=t if t else extended(15)
                literals(n+3);state=4;continue
            distance=1+(t>>2)+(byte()<<2)
            n=2
            if state==4:distance+=2048;n=3
            tail=t&3
        elif t>=64:
            distance=1+((t>>2)&7)+(byte()<<3);n=(t>>5)+1;tail=t&3
        elif t>=32:
            n=t&31
            if not n:n=extended(31)
            n+=2;w=word();distance=1+(w>>2);tail=w&3
        else:
            n=t&7
            if not n:n=extended(7)
            n+=2;w=word();distance=((t&8)<<11)+(w>>2);tail=w&3
            if distance==0:
                if t!=17 or w!=0 or p!=len(raw) or len(out)!=expected:raise ValueError('LZO invalid end')
                return bytes(out)
            distance+=16384
        copy(distance,n);literals(tail);state=tail
