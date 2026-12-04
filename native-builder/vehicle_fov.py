"""Source-pinned offline vehicle/mount camera candidates; no game writes."""
import hashlib, pathlib, struct
PATCH_SHA='64f00103c2c0f449c695f9201ab43788bffcd01b47b95ac15be2d97092599cc1'
PAIRS=((0xd0558b01,0xd2412148),(0xd0558b01,0x34218ea9))
LEVELS=tuple(range(75,121,5))
KEYS={
'vehicle':set('''011cdfed256943bc 05ef5eafbe7b9b73 08581d7638889b73 0a3521a5851a8a67 0ac31d21bb6d1467 0b17aa41388d810a 0c07602363a1de73 0c1eccc907618f73 0dc110b7256947ed 0dc540fd1aa09da8 0dcde07bef7b9da8 0e08cea267f19da8 0e0a47631aa647ed 0e8afde839cd9b73 0e8bbcbc256ede73 0f5d30c971bc5473 0fcc32ed242bde73 108bd6fedca83d27 13d8d72818d64562 159dc8979aa35b4a 164d937e52831f0f 16b3760c202312b9 16c3f66f15581033 2e1814fc6712ae7b 60054b5ae720d8a9 610406cbdca642f8 6129c746ab384072 612d9d2ffb7d4072 6265b4ad54770123 626672faef7d4f4e 627fc675e8e088ec 6321f5f73eed5023 633b9371fda70b0b 64291d31ab5ec40b 64b9289a5ee1c54e 65071ce9e12f89a9 6514270937783d23 663263ed2c8d804e 6770fde97ccb4f4e 6774aa34a9b1804e 6775e79b1c7e804e 67f2cea0e2ca0572 6ad7fcf97037720b 7132f76f5c320a4b 78a41f3865194563 7a3f8183114d5163 7a5a6d0a08618dfd 7aafe30c4e4903ac 7e7b4412c471d8ac 88763555ac503703 8b35b1793bf37be4 8dfc2f713f3fd003 8f0d17e338359da1 a0226b2a07bc52ae a606b26c085b5475 a60c9df203334075 a6d6b8171fe90a49 a6d6bd0c253207ff a74e0461b025ca75 a74e0f0cb0231175 a74f42a0c9219b75 a882e0c65fa83bff a9321b02cae84075 a9add42314f952ae aaf4f768595e4075 aaff9a60f5219b75 abacb6d73fee9ceb abbc453f8ead4075 ac230e47cffeca75 ad60d9b64c1e5475 ad62542b8bbbca75 ad625f4405e63fae aea5f27f9c764075 afe852f1cc308f75 b23e0530f7308dfa b469ffe5d41c5164 b4e29a72625b52ab b5b43b4ae271db64 b7b10c6fcf1f13fa b9a5fb1879661521 c2b5fb8130223648 c396f8309c7588ea c4682d3c558cc548 c4e85efef6e203af c825161af3f23648 c8b2b814d0ee9f25 d76da99a62260b08 da9af6032d7213fb debb90c4c53c1f08 df1ac42c631f16ef dfe7a144905f8a65 e7b885df02ab9502 e887f2625533456f ebe64d826bfec9b4 ed336d72e1beda2a'''.split()),
'mount':set('607bc7cd68721523 7cef61cd352742fd b47c837225a916ee ba52ea8519e34135 c4e20bcb19334560 daf57d2fab5e46aa dc279e7fe7ba89aa e19e382eba2d006f e5c1fd4f53b49a3e e6cd7b72553c7d3e'.split())}
STORED={'vehicle':'9c4c367fd8258dfae47a0058c1b53f75ef4fb6e42ae5f2c4df7d9383ffc10fd5','mount':'7458035b9ac015dffddcdc273f058b895955dc4f1b5884a07e83f52f588018ca'}
DECODED={'vehicle':'9f8d8084ac028d8c43574213f5f6c284dad1007971ff246f26f793dacc2987a1','mount':'30d357d72d72b8fd6ea7bad89c8686a66b6325d5add82e22d1be1f5fe4afc8a9'}
def sha(raw):return hashlib.sha256(raw).hexdigest()
def aggregate(digests):
    return sha(''.join(k+v for k,v in sorted(digests.items())).encode('ascii'))
def selected(vehicle,mount):
    if len(KEYS['vehicle'])!=95 or len(KEYS['mount'])!=10 or KEYS['vehicle']&KEYS['mount']:
        raise ValueError('Vehicle target map coverage')
    levels={'vehicle':vehicle,'mount':mount}
    for v in levels.values():
        if v is not None and (type(v) is not int or v not in LEVELS):
            raise ValueError('Vehicle FOV outside pinned choices')
    return {kind:levels[kind] for kind in KEYS if levels[kind] is not None}

def read_sources(base,levels,view):
    if levels!=selected(levels.get('vehicle'),levels.get('mount')) or not levels:
        raise ValueError('Invalid vehicle selection')
    root=pathlib.Path(base).resolve()
    fat=root/'patch.fat';dat=root/'patch.dat'
    for p in (fat,dat):
        if p.is_symlink() or not p.is_file():raise ValueError('Missing or linked vehicle source')
    with fat.open('rb') as f:raw=f.read(128*1024**2+1)
    if len(raw)<32 or len(raw)>128*1024**2 or sha(raw)!=PATCH_SHA:raise ValueError('Vehicle stock FAT hash mismatch')
    sig,version,platform,subentries,subs,n=struct.unpack_from('<6I',raw)
    if (sig,version,platform,subentries,subs)!=(0x46415432,9,769,0,0) or len(raw)!=32+20*n or raw[-8:]!=bytes(8):
        raise ValueError('Vehicle stock FAT structure')
    wanted=set().union(*(KEYS[k] for k in levels));rows={}
    dat_size=dat.stat().st_size
    for a,b,flags,o,z in struct.iter_unpack('<5I',raw[24:-8]):
        key=f'{a:08x}{b:08x}'
        if key not in wanted:continue
        off=(o<<2)|(z>>30);size=z&0x3fffffff
        if key in rows or flags&3!=1 or not 0<size<=16*1024**2 or off+size>dat_size:
            raise ValueError('Vehicle source record '+key)
        rows[key]=(flags,off,size)
    if set(rows)!=wanted:raise ValueError('Vehicle stock coverage')
    result={}
    with dat.open('rb') as f:
        for kind,value in levels.items():
            payloads={};stored_hashes={}
            for key in sorted(KEYS[kind]):
                flags,off,size=rows[key];f.seek(off);stored=f.read(size)
                if len(stored)!=size:raise ValueError('Vehicle truncated payload '+key)
                stored_hashes[key]=sha(stored)
                payloads[key]=view['lzo1x_decode'](stored,flags>>2)
            if aggregate(stored_hashes)!=STORED[kind] or aggregate({k:sha(v) for k,v in payloads.items()})!=DECODED[kind]:
                raise ValueError('Vehicle source payload digest mismatch '+kind)
            result.update(payloads)
    return result

def read_and_edit(base,levels,view):
    original=read_sources(base,levels,view)
    result={key:view['edit_fields'](original[key],dict.fromkeys(PAIRS,level))
            for kind,level in levels.items() for key in KEYS[kind]}
    return result,{'targets':{k:len(KEYS[k]) for k in levels},'requested_degrees':levels,
                   'fov_fields':2*len(result),'output_payload_aggregate_sha256':aggregate({k:sha(v) for k,v in result.items()}),
                   'staged':True,'game_effect_verified':False,'archive_precedence_verified':False}
