"""Read-only static inspection of the provided DLL and two SDK ZIPs. Python stdlib only."""
import argparse, hashlib, json, pathlib, struct, zipfile

def digest(data): return hashlib.sha256(data).hexdigest()
def u32(data, offset): return struct.unpack_from('<I',data,offset)[0]
def inspect(data):
    result=[]; start=0
    while (pos:=data.find(b'DXBC',start))>=0:
        start=pos+4
        try:
            size=u32(data,pos+24); count=u32(data,pos+28)
            if not 1<=count<=64 or not 32+4*count<=size<=len(data)-pos: continue
            blob=data[pos:pos+size]; bindings=[]; kind=None; cb=None
            for i in range(count):
                off=u32(blob,32+4*i)
                if off+8>size: raise ValueError('chunk header')
                length=u32(blob,off+4)
                if length>size-off-8: raise ValueError('chunk length')
                chunk=blob[off+8:off+8+length]; tag=blob[off:off+4]
                if tag in (b'SHDR',b'SHEX'):
                    kind={0:'pixel',1:'vertex',2:'geometry',3:'hull',4:'domain',5:'compute'}.get(u32(chunk,0)>>16,'unknown')
                if tag!=b'RDEF': continue
                cb,_,n,table=struct.unpack_from('<4I',chunk)
                if n>1024 or table+32*n>len(chunk): raise ValueError('binding table')
                for j in range(n):
                    name,t,ret,dim,samples,slot,num,flags=struct.unpack_from('<8I',chunk,table+32*j)
                    if name>=len(chunk): raise ValueError('binding name')
                    bindings.append(dict(name=chunk[name:].split(b'\0',1)[0].decode('ascii','replace'),type=t,return_type=ret,dimension=dim,samples=samples,slot=slot,count=num))
            result.append(dict(file_offset=hex(pos),size=size,stage=kind,constant_buffers=cb,bindings=bindings,sha256=digest(blob)))
        except (struct.error,ValueError): continue
    return result

def dll_map(path):
    result={}
    with zipfile.ZipFile(path) as z:
        for item in z.infolist():
            name=item.filename.replace('\\','/').lower()
            if not name.endswith('.dll') or '/development/' in '/'+name or '_artifacts/' in name: continue
            base=name.rsplit('/',1)[-1]
            if base not in {'sl.interposer.dll','sl.common.dll','sl.dlss.dll','nvngx_dlss.dll'}: continue
            if base in result: raise ValueError('ambiguous DLL: '+base)
            h=hashlib.sha256()
            with z.open(item) as f:
                for chunk in iter(lambda:f.read(1024*1024),b''): h.update(chunk)
            result[base]={'sha256':h.hexdigest(),'size':item.file_size,'path':item.filename}
    return result

def main():
    p=argparse.ArgumentParser();p.add_argument('txaa',type=pathlib.Path);p.add_argument('sdk',type=pathlib.Path);p.add_argument('runtime',type=pathlib.Path);a=p.parse_args()
    data=a.txaa.read_bytes(); sdk=dll_map(a.sdk); runtime=dll_map(a.runtime)
    print(json.dumps({'txaa_sha256':digest(data),'shaders':inspect(data),'sdk':sdk,'runtime':runtime,'matching':{k:k in runtime and v['sha256']==runtime[k]['sha256'] for k,v in sdk.items()}},indent=2))
if __name__=='__main__':main()
