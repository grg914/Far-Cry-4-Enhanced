"""Private, source-pinned Viewmodel FOV analysis and byte editing.
No game writes. Independent bounded reader of FCbn v2, based on the format
documented by Gibbed.Dunia2 (BinaryObjectFile, BinaryObject, StreamHelpers):
https://github.com/gibbed/Gibbed.Dunia2/tree/master/Gibbed.Dunia2.FileFormats
This restricted editor preserves backward references and rejects shared FOV
values or objects. It is not a general FCB converter.
"""
import hashlib, io, json, math, pathlib, re, struct, zipfile
import xml.etree.ElementTree as ET

PACKAGE='Selectable Viewmodel FOV.a3'
PACKAGE_SHA='af028159790514a431dd52a7a920c53007b8f6506311430a39438e206a7039c7'
PACKAGE_SIZE=922823
INFO_SHA='5ff97252867e653a4c410b044371d4a1bcdbff212dc52b51fe5a7427256dfc90'
REPLACE_SHA='b77ce031b9e9a9e2e657f90595defd1a6986ff5840802e8eba29edf499d6ae1c'
LEVELS=tuple(range(75,121,5))
PAIRS=((0xFC33DE57,0xDCD2897C),(0xA677A77D,0x7F67FE98))
NAMES=(('CommonProperties','fNearFovDegrees'),('DriveAndShoot','fDriveAndShootNearFOVDegrees'))

TARGET_MAP_SHA='fd6f9bdb1d6f6c0a63c19459701ad9d67311a0c8dca2013e72c0fce04b6e8269'

def pinned_targets(requested):
    if type(requested) is not int or requested not in LEVELS:
        raise ValueError('Viewmodel FOV outside pinned choices')
    manifest=json.loads(pathlib.Path(__file__).with_name('viewmodel-targets.json').read_text(encoding='utf-8'))
    keys=manifest['keys'];fixed=set(manifest['fixed_keys'])
    if manifest['schema']!=1 or manifest['source_package_sha256']!=PACKAGE_SHA or manifest['map_sha256']!=TARGET_MAP_SHA:
        raise ValueError('Viewmodel target manifest identity')
    if len(keys)!=240 or len(set(keys))!=240 or len(manifest['fixed_keys'])!=3 or len(fixed)!=3 or not fixed<=set(keys) or any(not re.fullmatch(r'[0-9a-f]{16}',k) for k in keys):
        raise ValueError('Viewmodel target manifest coverage')
    canonical=''.join(k+('fixed90/100' if k in fixed else 'requested')+'\n' for k in sorted(keys))
    if hashlib.sha256(canonical.encode('ascii')).hexdigest()!=TARGET_MAP_SHA:
        raise ValueError('Viewmodel target manifest digest')
    return {k:((90,100) if k in fixed else (requested,requested)) for k in keys}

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
    parsed=parse_metadata(info,replace,requested,key)
    if parsed!=pinned_targets(requested):raise ValueError('Viewmodel package target map mismatch')
    return parsed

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
    return edit_fields(raw,dict(zip(PAIRS,(near,drive))))

def edit_fields(raw,desired):
    if not desired or any(type(v) is not int or v not in LEVELS for v in desired.values()):
        raise ValueError('FOV outside pinned choices')
    nodes,fields,links=fcb_layout(raw);found={};out=bytearray(raw)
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

def lzo1x_decode(raw, expected, *, limit=16*1024*1024):
    """Bounded raw LZO1X reader for original Dunia stored records.
    No external DLL. Reject incomplete, oversized and trailing streams.
    Only classic LZO1X, not versioned LZO-RLE.
    """
    if type(limit) is not int or not 0<limit<=128*1024**2 or type(expected) is not int or not 0<expected<=limit or len(raw)>limit or len(raw)<3:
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

def payload_digest(raw):
    return hashlib.sha256(raw).hexdigest()

def aggregate_payloads(payloads):
    return payload_digest(''.join(k+payload_digest(raw) for k,raw in sorted(payloads.items())).encode('ascii'))

def read_stock_targets(base,targets):
    """Load exactly the stock target set, pinned to two independently audited
    indexes and aggregate decoded-payload digests. Never modify sources.
    A whole DAT hash is not required: every decoded target is authenticated.
    """
    root=pathlib.Path(base).resolve()
    evidence=json.loads((pathlib.Path(__file__).resolve().parent.parent/'audit/module-overlap-evidence.json').read_text(encoding='utf-8'))['viewmodel_source_validation']
    multi=evidence['installed_archive_location']['multicommon']
    multi_keys=set(multi['records'])
    keys=set(targets)
    if len(keys)!=240 or len(multi_keys)!=46 or not multi_keys<=keys:
        raise ValueError('Viewmodel stock target coverage mismatch')
    specs=(('patch.fat',evidence['stock_source_validation']['patch_fat_sha256'],keys-multi_keys,194,
            evidence['stock_source_validation']['input_aggregate_sha256'],None),
           (multi['archive'],multi['sha256'],multi_keys,46,
            evidence['multicommon_payload_validation']['decoded_aggregate_sha256'],multi['records']))
    output={};counts={}
    for relative,expected_fat,wanted,expected_count,expected_payloads,expected_records in specs:
        fat=root/relative;dat=fat.with_suffix('.dat')
        for path in (fat,dat):
            if not path.is_file() or not path.resolve().is_relative_to(root):raise ValueError('Missing or external Viewmodel source '+relative)
        with fat.open('rb') as f:index=f.read(128*1024**2+1)
        if len(index)<32 or len(index)>128*1024**2 or payload_digest(index)!=expected_fat:
            raise ValueError('Viewmodel stock FAT hash mismatch '+relative)
        sig,version,platform,subentries,subs,n=struct.unpack_from('<6I',index)
        if (sig,version,platform,subentries,subs)!=(0x46415432,9,769,0,0) or len(index)!=32+20*n or index[-8:]!=bytes(8):
            raise ValueError('Viewmodel stock FAT structure '+relative)
        records={}
        for a,b,flags,o,z in struct.iter_unpack('<5I',index[24:-8]):
            key=f'{a:08x}{b:08x}'
            if key not in wanted:continue
            row=[flags,(o<<2)|(z>>30),z&0x3fffffff]
            if key in records:raise ValueError('Viewmodel duplicate stock key '+key)
            if expected_records is not None and row!=expected_records[key]:raise ValueError('Viewmodel stock record mismatch '+key)
            records[key]=row
        if set(records)!=wanted or len(records)!=expected_count:raise ValueError('Viewmodel incomplete stock index '+relative)
        payloads={}
        with dat.open('rb') as f:
            for key,(flags,offset,size) in sorted(records.items()):
                if flags&3!=1 or not 0<size<=16*1024**2:raise ValueError('Viewmodel stock compression '+key)
                f.seek(offset);stored=f.read(size)
                if len(stored)!=size:raise ValueError('Viewmodel truncated stock payload '+key)
                payloads[key]=lzo1x_decode(stored,flags>>2)
        if aggregate_payloads(payloads)!=expected_payloads:raise ValueError('Viewmodel stock payload digest mismatch '+relative)
        output.update(payloads);counts[relative]=len(payloads)
    if set(output)!=keys:raise ValueError('Viewmodel incomplete stock payloads')
    return output,counts
