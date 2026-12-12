"""Select only three exact stock profile attributes; no install or renderer hook."""
import hashlib
import pathlib
import runpy
import struct
import xml.etree.ElementTree as ET

HERE = pathlib.Path(__file__).resolve().parent
KEY = '5c8ccadf9d542a47'
STOCK_SHA = '7be5a91cfac6bfa2262fb7ca1d7de293331918a1a9be237cc0ed8bb7d4cac413'
FAT_SHA = '64f00103c2c0f449c695f9201ab43788bffcd01b47b95ac15be2d97092599cc1'
STORED_SHA = '8b5dfdf74c408363ef20f430d6e0ef4b0d5b0d86bd3707eba0557ede5c1f0a1c'
RECORD = (153005, 1826915095, 4125)
# Offsets measured on the exact reconstructed stock XML, independently
# authenticated against the original patch.dat decoded hash.
MIP = ('TextureResolution','AlwaysMip0Loading',11683,'0','1')
TERRAIN = (('Terrain','TerrainDetailBlendViewDistance',20765,'200','400'),
           ('Terrain','TerrainDetailViewDistance',20717,'200','400'))
OUTPUT_SHA = {
    (True,False):'e01ad9079a31ea95a4103815bffc6c043bd2686cff80ddc036afe12aac06d03d',
    (False,True):'93ebe6defab15e53ad48c8509667348f606e0482cdf0485683223aeaaa83b7da',
    (True,True):'dfc9a69adedc9b972839ebc9c33e3baadeb0bb599c40eaab3c1a70e399fda490',
}
def sha(raw):
    return hashlib.sha256(raw).hexdigest()

def patch_bytes(raw, edits):
    tree = ET.fromstring(raw)
    if tree.tag != 'Profile':
        raise ValueError('profile root')
    out = bytearray(raw)
    spans = set()
    for group, field, offset, old, new in edits:
        groups = tree.findall(group)
        nodes = [] if len(groups)!=1 else [x for x in groups[0].findall('quality') if x.get('id')=='ultrahigh']
        before, after = old.encode('ascii'), new.encode('ascii')
        prefix = field.encode('ascii') + b'="'
        if len(nodes)!=1 or nodes[0].get(field)!=old or len(before)!=len(after):
            raise ValueError('profile field mismatch '+field)
        if offset<len(prefix) or offset+len(before)>=len(raw) or raw[offset-len(prefix):offset]!=prefix or raw[offset:offset+len(before)]!=before or raw[offset+len(before):offset+len(before)+1]!=b'"':
            raise ValueError('profile offset mismatch '+field)
        span = set(range(offset,offset+len(before)))
        if span & spans:
            raise ValueError('overlapping edits')
        spans.update(span)
        out[offset:offset+len(before)] = after
        nodes[0].set(field,new)
    result = bytes(out)
    if ET.tostring(ET.fromstring(result))!=ET.tostring(tree):
        raise ValueError('unexpected semantic profile change')
    return result

def stage(raw, mip, terrain):
    if type(mip) is not bool or type(terrain) is not bool or not (mip or terrain):
        raise ValueError('explicit material detail choice required')
    if sha(raw)!=STOCK_SHA:
        raise ValueError('stock render profile hash mismatch')
    edits = ((MIP,) if mip else ()) + (TERRAIN if terrain else ())
    result = patch_bytes(raw,edits)
    if sha(result)!=OUTPUT_SHA[(mip,terrain)]:
        raise ValueError('material detail output hash mismatch')
    return result, {'stock_sha256':STOCK_SHA,'output_sha256':sha(result),
                    'edits':[{'group':g,'level':'ultrahigh','field':k,'before':v,'after':w}
                             for g,k,_,v,w in edits],
                    'game_effect_verified':False,'dlss_compatibility_verified':False}

def read_stock(root):
    root = pathlib.Path(root).resolve()
    fat,dat = root/'patch.fat',root/'patch.dat'
    if any(p.is_symlink() or not p.is_file() or not p.resolve().is_relative_to(root) for p in (fat,dat)):
        raise ValueError('missing original patch pair')
    with fat.open('rb') as f:
        raw=f.read(33+20*73052)
    if sha(raw)!=FAT_SHA or len(raw)!=32+20*73052 or struct.unpack_from('<6I',raw)!=(0x46415432,9,769,0,0,73052) or raw[-8:]!=bytes(8):
        raise ValueError('original patch FAT mismatch')
    found=[]
    for a,b,flags,o,z in struct.iter_unpack('<5I',raw[24:-8]):
        if f'{a:08x}{b:08x}'==KEY:
            found.append((flags,(o<<2)|(z>>30),z&0x3fffffff))
    if found!=[RECORD]:
        raise ValueError('stock profile record mismatch')
    flags,offset,size=RECORD
    with dat.open('rb') as f:
        f.seek(offset)
        stored=f.read(size)
    if len(stored)!=size or sha(stored)!=STORED_SHA:
        raise ValueError('original profile stored hash mismatch')
    decode=runpy.run_path(str(HERE/'viewmodel.py'))['lzo1x_decode']
    decoded=decode(stored,flags>>2)
    if sha(decoded)!=STOCK_SHA:
        raise ValueError('original decoded profile hash mismatch')
    return decoded

def prepare(root,chosen,mip,terrain):
    if KEY in chosen:
        raise ValueError('material detail overlaps another render profile')
    return stage(read_stock(root),mip,terrain)
