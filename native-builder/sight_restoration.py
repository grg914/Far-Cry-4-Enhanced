"""Private, opt-in Sharper Vanilla Sights staging. No installation.

Only the five audited XBTs, using their exact Golden Path package identity,
the original local common/patch archives, and the existing native merge.
No third-party texture bytes or executable code are distributed.
"""
import hashlib
import io
import pathlib
import runpy
import struct
import zipfile

HERE = pathlib.Path(__file__).resolve().parent
PACKAGE = "Ceano's Sharper Vanilla Sights.a3"
PACKAGE_SHA = '7a0dd469cf80f112d461ddf2fe577c283f3179bfda1baaaf45f0211a18827be2'
PACKAGE_SIZE = 1367583
PACKAGE_OFFSET = 78744905
# Audited info.xml maps these source filenames into
# graphics/_common/_textures/weapons/_shared/ (CRC64/ISO).
TARGETS = {
    'reticle_01.xbt': ('41d3136358e57599','d263838be81a3bf37839bc2d38e572aaca508109a2a0c93ad5cbc3ba3d2e9973',22036),
    'reticle_02.xbt': ('41d313635a357599','ade097d8bee79c828e3948c609129740dea0d88985cccafb5c923dde0a835bf8',22036),
    'reticle_03.xbt': ('41d313635b857599','6b1e3e7efaff990655f2a4bd3f5ac9e60dce6bcf6cf8d5195618d6f9bb55781d',11100),
    'reticle_04.xbt': ('41d313635f957599','30acb502667a6ab5dd838ae814992f56af8392be80809adc19de0373b1b82759',22036),
    'sight_06_d.xbt': ('3ffe9931b8fbf6d9','10e6b3ed4aef8c88fef3a8fe3abb6500194b2e728be83e500f1e53e0ae99a85b',87572),
}
KEYS = frozenset(v[0] for v in TARGETS.values())
FORMAT_TRANSITIONS = frozenset(TARGETS[n][0] for n in ('reticle_01.xbt','reticle_02.xbt','reticle_04.xbt'))
# Existing exact original archive identities from audit/lua_native_references.py.
PINS = {
    'common': ('d735442e3917dc81238bc5b697510c3001e787ff18d1918c2004fef0c04cbe8a',
               '53aac0426c57d3d1887f485b3e8f510753ae8eb536203294f14dbb973f9c944a',3281),
    'patch': ('64f00103c2c0f449c695f9201ab43788bffcd01b47b95ac15be2d97092599cc1',
              '26bf2fa473d5104cddc3789e496ac38dc27b253657e41d27fdc89901dda732c0',73052),
}
LIMIT = 16 * 1024 * 1024

def digest(raw):
    return hashlib.sha256(raw).hexdigest()

def texture_info(raw):
    # Narrow observed FC4 XBT v0x70 wrapper and legacy DDS BC1/BC3 2D layout.
    # Not a general XBT reader, nor a proof of correct image alpha/content.
    if not 164 <= len(raw) <= LIMIT or raw[:4] != b'TBX\0':
        raise ValueError('unsupported XBT signature/size')
    if struct.unpack_from('<II',raw,4) != (0x70,36) or raw[36:40] != b'DDS ':
        raise ValueError('unsupported XBT wrapper')
    h = struct.unpack_from('<32I',raw,36)
    height,width,linear,depth,mips = h[3:8]
    if h[1]!=124 or h[19]!=32 or h[20]!=4 or h[28]!=0 or depth!=0:
        raise ValueError('unsupported DDS layout')
    fmt = raw[120:124]
    if fmt not in (b'DXT1',b'DXT5') or not (1<=width<=4096 and 1<=height<=4096):
        raise ValueError('unsupported DDS format/dimensions')
    if mips != max(width,height).bit_length():
        raise ValueError('incomplete mip chain')
    block = 8 if fmt==b'DXT1' else 16
    def size(w,h):
        return ((w+3)//4)*((h+3)//4)*block
    total = sum(size(max(1,width>>i),max(1,height>>i)) for i in range(mips))
    if linear!=size(width,height) or len(raw)!=164+total:
        raise ValueError('DDS payload length mismatch')
    return {'width':width,'height':height,'mips':mips,'format':fmt.decode('ascii')}

def read_package(path):
    path = pathlib.Path(path)
    # The .bin route reads only the pinned package span. The .zip route
    # requires a readable ZIP directory; do not repair a truncated archive.
    if path.suffix.lower()=='.zip':
        with zipfile.ZipFile(path) as outer:
            matches = [i for i in outer.infolist() if i.filename=='_FC4_GoldenPath.bin']
            if len(matches)!=1 or matches[0].file_size < PACKAGE_OFFSET+PACKAGE_SIZE:
                raise ValueError('Golden Path container missing')
            with outer.open(matches[0]) as f:
                f.seek(PACKAGE_OFFSET)
                data=f.read(PACKAGE_SIZE)
    else:
        with path.open('rb') as f:
            if path.suffix.lower()=='.bin':
                if f.read(7)!=b'IMCF\x04\x02\x00':
                    raise ValueError('Golden Path container header')
                f.seek(PACKAGE_OFFSET)
                data=f.read(PACKAGE_SIZE)
            elif path.suffix.lower()=='.a3':
                data=f.read(PACKAGE_SIZE+1)
            else:
                raise ValueError('expected Golden Path .bin/.zip or exact .a3')
    if len(data)!=PACKAGE_SIZE or digest(data)!=PACKAGE_SHA:
        raise ValueError('Sharper Sights package identity mismatch')
    result={}
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        names=z.namelist()
        if len(names)!=7 or set(names)!=set(TARGETS)|{'info.xml','topleft.jpg'}:
            raise ValueError('Sharper Sights unexpected members')
        for name,(key,sha,n) in TARGETS.items():
            if z.getinfo(name).file_size!=n:
                raise ValueError('texture size mismatch')
            raw=z.read(name)
            if digest(raw)!=sha:
                raise ValueError('texture hash mismatch')
            texture_info(raw)
            result[key]=raw
    return result

def stock_records(raw,n,dat_size):
    if len(raw)!=32+20*n or struct.unpack_from('<6I',raw)!=(0x46415432,9,769,0,0,n) or raw[-8:]!=bytes(8):
        raise ValueError('unsupported original FAT layout')
    records={}
    for a,b,flags,o,z in struct.iter_unpack('<5I',raw[24:-8]):
        key=f'{a:08x}{b:08x}'
        if key not in KEYS:
            continue
        offset=(o<<2)|(z>>30);size=z&0x3fffffff
        if key in records or not 0<size<=LIMIT or offset+size>dat_size or (flags&3) not in (0,1):
            raise ValueError('invalid targeted original record '+key)
        records[key]=(flags,offset,size)
    return records

def read_stock(root):
    root=pathlib.Path(root).resolve()
    decode=runpy.run_path(str(HERE/'viewmodel.py'))['lzo1x_decode']
    found={}
    for archive,(fat_sha,dat_sha,n) in PINS.items():
        fat=root/(archive+'.fat'); dat=root/(archive+'.dat')
        if any(p.is_symlink() or not p.is_file() or not p.resolve().is_relative_to(root) for p in (fat,dat)):
            raise ValueError('missing original archive '+archive)
        with fat.open('rb') as f:
            raw=f.read(33+20*n)
        if digest(raw)!=fat_sha:
            raise ValueError('original FAT identity mismatch '+archive)
        with dat.open('rb') as f:
            if hashlib.file_digest(f,'sha256').hexdigest()!=dat_sha:
                raise ValueError('original DAT identity mismatch '+archive)
            f.seek(0,2)
            for key,(flags,offset,size) in stock_records(raw,n,f.tell()).items():
                f.seek(offset)
                stored=f.read(size)
                if len(stored)!=size:
                    raise ValueError('short original DAT read')
                payload=decode(stored,flags>>2) if flags&3 else stored
                if key in found and found[key]!=payload:
                    raise ValueError('distinct original archive candidates; precedence unresolved '+key)
                found[key]=payload
    if set(found)!=KEYS:
        raise ValueError('original sights not completely located in pinned common/patch')
    return found

def compare(stock,replacements):
    if set(stock)!=KEYS or set(replacements)!=KEYS:
        raise ValueError('incomplete five-texture transaction')
    rows=[]
    for key in sorted(KEYS):
        a,b=texture_info(stock[key]),texture_info(replacements[key])
        # Start with unchanged dimensions and full mip counts only. A format
        # transition is explicitly limited to the three known candidate keys.
        if (a['width'],a['height'],a['mips'])!=(b['width'],b['height'],b['mips']):
            raise ValueError('stock dimensions/mips differ '+key)
        if a['format']!=b['format'] and not (key in FORMAT_TRANSITIONS and a['format']=='DXT1' and b['format']=='DXT5'):
            raise ValueError('unapproved DDS format transition '+key)
        rows.append({'key':key,'stock':a,'replacement':b,'stock_sha256':digest(stock[key]),
                     'replacement_sha256':digest(replacements[key]),
                     'changed':stock[key]!=replacements[key]})
    return rows

def prepare(root,source,chosen):
    # Existing modules must not be silently overwritten. This also rejects
    # the known Weapons 014 overlap (four distinct, one identical).
    if KEYS & set(chosen):
        raise ValueError('Sharper Sights overlaps selected native resources')
    replacements=read_package(source)
    rows=compare(read_stock(root),replacements)
    return replacements,{'package':PACKAGE,'package_sha256':PACKAGE_SHA,'textures':rows,
                         'staged':True,'archive_precedence_verified':False,'game_effect_verified':False}
