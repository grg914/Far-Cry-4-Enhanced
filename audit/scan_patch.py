"""Read-only FAT v9 / LZO shader inventory. No execution or extraction of game code."""
import argparse, collections, json, pathlib, struct, runpy
# Share the dependency-free, bounded decoder already validated on Windows.
# Keep this scanner's original 128 MiB per-record limit.
_decoder=runpy.run_path(str(pathlib.Path(__file__).resolve().parent.parent/'native-builder/viewmodel.py'))['lzo1x_decode']
def decompress(data,size):
    return _decoder(data,size,limit=128*1024**2)
shader_inspect = runpy.run_path(str(pathlib.Path(__file__).with_name('fc4_shader_inspect.py')))['inspect']
def scan(fat):
    b=fat.read_bytes(); dat=fat.with_suffix('.dat'); size=dat.stat().st_size
    sig,ver,platform,subentries,subs,n=struct.unpack_from('<6I',b)
    if (sig,ver,subentries,subs)!=(0x46415432,9,0,0) or len(b)!=32+20*n or b[-8:]!=bytes(8): raise ValueError('Unsupported FAT')
    stats=collections.Counter(); findings=[]; hints=[]; seen=set(); errors=[]
    terms=(b'motionvector',b'motion_vector',b'velocitybuffer',b'velocitymap',b'jitteroffset',b'previousviewprojection',b'prevviewproj',b'renderscale',b'resolution scale',b'dynamicresolution')
    entries=[]
    for a,h,x,o,z in struct.iter_unpack('<5I',b[24:-8]):
        key=f'{a:08x}{h:08x}';off=(o<<2)|(z>>30);length=z&0x3fffffff
        if key in seen or off+length>size or x&3 not in (0,1):raise ValueError('Invalid FAT entry '+key)
        seen.add(key);entries.append((off,key,x,length))
    with dat.open('rb') as f:
        for off,key,x,length in sorted(entries):
            stats['entries']+=1
            if length>128*1024**2 or x>>2>128*1024**2:
                stats['skipped_size']+=1;continue
            f.seek(off);data=f.read(length)
            try:
                if x&3:
                    data=decompress(data,x>>2)
                    if len(data)!=x>>2: raise ValueError('size mismatch')
            except ValueError as e:
                stats['decode_errors']+=1
                if len(errors)<20:errors.append({'key':key,'error':str(e)})
                continue
            stats['decoded']+=1;stats['decoded_bytes']+=len(data)
            if b'DXBC' in data:
                shaders=shader_inspect(data)
                if shaders:
                    stats['resources_with_dxbc']+=1;stats['shaders']+=len(shaders)
                    findings.append({'key':key,'shaders':shaders})
            if len(data)<4*1024**2 and (data[:4] in (b'nbCF',b'FCbn') or b'DXBC' in data or data.lstrip().startswith(b'<')):
                low=data.lower(); matches=[t.decode() for t in terms if t in low]
                if matches:hints.append({'key':key,'terms':matches})
    return {'archive':fat.name,'stats':dict(stats),'errors':errors,'shader_resources':findings,'string_hints':hints}
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('fat',type=pathlib.Path,nargs='+');a=p.parse_args();print(json.dumps([scan(f) for f in a.fat],indent=2))
