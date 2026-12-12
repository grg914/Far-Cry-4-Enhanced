#!/usr/bin/env python3
"""Offline, hash-pinned builder. No network, no subprocess, no game writes."""
import argparse, hashlib, json, pathlib, struct, shutil, tempfile, contextlib, os
import xml.etree.ElementTree as ET
import io, zipfile, runpy
HERE=pathlib.Path(__file__).resolve().parent
M=json.loads((HERE/'native-manifest.json').read_text()); G=json.loads((HERE/'golden-audit.json').read_text())
def sha(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
def require(p,h):
    if not p.is_file() or sha(p)!=h:raise ValueError(f'Fichier absent ou SHA-256 différent : {p}')
def pair(folder,key):
    p=pathlib.Path(folder)/'patch_hd.fat'; d=p.with_suffix('.dat')
    require(p,M['sources'][key]['fat']);require(d,M['sources'][key]['dat']);return p,d
# Independent implementation of the documented FAT2 v9 layout (Gibbed Dunia2 reference).
def index(p,d):
    b=p.read_bytes(); sig,version,platform,subentries,subs,n=struct.unpack_from('<6I',b)
    if (sig,version,subentries,subs)!=(0x46415432,9,0,0) or len(b)!=32+20*n or b[-8:]!=bytes(8):raise ValueError('FAT non pris en charge')
    result={};size=d.stat().st_size
    for a,h,x,o,z in struct.iter_unpack('<5I',b[24:-8]):
        k=f'{a:08x}{h:08x}';offset=(o<<2)|(z>>30);length=z&0x3fffffff
        if k in result or offset+length>size or (x&3) not in (0,1):raise ValueError('Entrée FAT invalide')
        result[k]=(x,offset,length)
    return platform,result

# Pinned metadata only; the original XML is never distributed. See
# audit/module-overlap-evidence.json for actual-source verification.
DOF_PROFILE_KEY='5c8ccadf9d542a47'
DOF_PACKAGE='DOF Remover FC4.a3'
DOF_PACKAGE_SHA='bc84e0db7387d73eaaa1d19c700b08102f3aedc615b9e7e780ffc3d7dcf0c39f'
DOF_RESOURCE_SHA='bf1efc3d69d77a893039371fcb1a2ec7600f330612e5e4cc8b2e8239cd210ae6'
DOF_GRAPHICS_SHA='0310aa1b04483e884c1695db885f0e9d8d66d68a33d7512ac2b52927fca7b88f'
DOF_MERGED_SHA='2e6c7b6440305e0352cf8bf22efc48dd2da2d9540cb25cc603813c97cb13f985'
DOF_STOCK_SHA='7be5a91cfac6bfa2262fb7ca1d7de293331918a1a9be237cc0ed8bb7d4cac413'
DOF_STOCK_MERGED_SHA='deab932f2203a79eaadc3b69b90d91b37a648cbd279a6616dbbf4da53d236244'
DOF_RESOURCE_SIZE=38203
DOF_OFFSETS=(7138,7175,7421,7458,7681,7718,7945,7982,8210,8247)
# Restore the original patch profile from the exact local mod version.
# These are attribute values and line ranges, not a distributed game asset.
DOF_STOCK_RESTORE=(
    (0,2,0,()),
    (162,163,6,(('Bloom','1'),)),
    (166,170,6,(('PostFxQuality','low'),('TextureQuality','low'),('WaterQuality','low'),('VegetationQuality','low'))),
    (172,173,6,(('LightingQuality','high'),)),
    (239,240,10,(('FXAALevel','1'),)),
    (241,243,10,(('GameDepthOfField','1'),('CinematicDepthOfField','1'))),
    (252,254,10,(('GameDepthOfField','1'),('CinematicDepthOfField','1'))),
    (259,261,10,(('PostFXLevel','2'),('FXAALevel','1'))),
    (262,264,10,(('GameDepthOfField','1'),('CinematicDepthOfField','1'))),
    (282,285,10,(('GameDepthOfField','1'),('CinematicDepthOfField','1'),('MotionBlur','1'))),
    (971,972,10,(('Use16BitFormat','1'),)),
    (1003,1004,10,(('Use16BitFormat','1'),)),
    (1121,1122,10,(('SunShadowRange0','5'),)),
    (1124,1126,10,(('ShadowMapSize','4096'),('CascadedShadowMapSize','4096'))),
    (1149,1149,10,(('NvidiaPCSSLightSize','0.1'),('NvidiaPCSSMaxThreshold','15'))),
)
DOF_LEVELS=('low','medium','high','veryhigh','ultrahigh')
DOF_FIELDS=('CinematicDepthOfField','GameDepthOfField')

def merge_dof_profile(raw,*,stock=False):
    # Exact-version byte patch, never apply guessed offsets to another input.
    source_hash=DOF_STOCK_SHA if stock else DOF_GRAPHICS_SHA
    result_hash=DOF_STOCK_MERGED_SHA if stock else DOF_MERGED_SHA
    if hashlib.sha256(raw).hexdigest()!=source_hash:
        raise ValueError('DOF profile source hash mismatch')
    expected=ET.fromstring(raw);post=expected.findall('Post')
    if expected.tag!='Profile' or len(post)!=1:
        raise ValueError('DOF profile structure mismatch')
    qualities=post[0].findall('quality')
    if tuple(q.get('id') for q in qualities)!=DOF_LEVELS:
        raise ValueError('DOF quality levels mismatch')
    for q in qualities:
        for key in DOF_FIELDS:
            if q.get(key)!='1':raise ValueError('DOF source field mismatch')
            q.set(key,'0')
    if len(DOF_OFFSETS)!=len(DOF_LEVELS)*len(DOF_FIELDS) or len(set(DOF_OFFSETS))!=len(DOF_OFFSETS):
        raise ValueError('DOF edit map mismatch')
    result=bytearray(raw)
    for offset in DOF_OFFSETS:
        if not 0<=offset<len(raw) or raw[offset]!=ord('1'):
            raise ValueError('DOF source byte mismatch')
        result[offset]=ord('0')
    result=bytes(result)
    if hashlib.sha256(result).hexdigest()!=result_hash or ET.tostring(ET.fromstring(result))!=ET.tostring(expected):
        raise ValueError('DOF merged profile verification failed')
    return result

def restore_stock_dof_profile(package):
    # One exact package, bounded XML member, no extraction or network.
    if hashlib.sha256(package).hexdigest()!=DOF_PACKAGE_SHA:
        raise ValueError('DOF package source hash mismatch')
    name='5C8CCADF9D542A47.Profile.xml'
    with zipfile.ZipFile(io.BytesIO(package)) as archive:
        if sorted(archive.namelist())!=sorted((name,'info.xml')) or archive.getinfo(name).file_size!=DOF_RESOURCE_SIZE:
            raise ValueError('DOF package layout mismatch')
        raw=archive.read(name)
    if hashlib.sha256(raw).hexdigest()!=DOF_RESOURCE_SHA:
        raise ValueError('DOF resource source hash mismatch')
    lines=raw.splitlines(keepends=True)
    for first,last,indent,attrs in reversed(DOF_STOCK_RESTORE):
        if not 0<=first<=last<=len(lines):raise ValueError('DOF restoration range mismatch')
        lines[first:last]=[(' '*indent+key+'="'+value+'"\r\n').encode('ascii') for key,value in attrs]
    # The restored stock hash is independently pinned to original patch.dat,
    # and the same semantic verifier checks all ten final DOF edits.
    return merge_dof_profile(b''.join(lines),stock=True)

# Blood source: one exact local .a3; keep only its verified resource.
BLOOD_PACKAGE='FC4 Blood Size Splatter.a3'
BLOOD_PACKAGE_SIZE=486593
BLOOD_PATH='generated/databases/generic/decal.ndb'
BLOOD_KEY='0c897afb2f2f549b'
BLOOD_RESOURCE_SIZE=16515
BLOOD_RESOURCE_SHA='72033dad876c2ff29cfe980b0747ffbb7038cee3fe1929d8e39437df917c0a1f'

def read_blood_resource(path):
    with pathlib.Path(path).open('rb') as f:package=f.read(BLOOD_PACKAGE_SIZE+1)
    if len(package)!=BLOOD_PACKAGE_SIZE or hashlib.sha256(package).hexdigest()!=M['blood']:
        raise ValueError('Blood package source hash mismatch')
    with zipfile.ZipFile(io.BytesIO(package)) as archive:
        expected=['generated/','generated/databases/','generated/databases/generic/',BLOOD_PATH,'info.xml','1.jpg']
        if sorted(archive.namelist())!=sorted(expected) or archive.getinfo(BLOOD_PATH).file_size!=BLOOD_RESOURCE_SIZE:
            raise ValueError('Blood package layout mismatch')
        raw=archive.read(BLOOD_PATH)
    if hashlib.sha256(raw).hexdigest()!=BLOOD_RESOURCE_SHA:
        raise ValueError('Blood resource source hash mismatch')
    return raw

def native(base,graphics,weapons,out,*,merge_dof=False,stock_dof=None,blood_resource=None,viewmodel_targets=None,vehicle_levels=None,sharper_sights=None,detail_mip0=False,terrain_detail=False,ads_scales=None):
    sources={'base':pair(base,'base')}
    if graphics:sources['graphics']=pair(graphics,'graphics')
    if weapons:sources['weapons']=pair(weapons,'weapons')
    indexes={k:index(*p) for k,p in sources.items()}; platform,baseindex=indexes['base']; chosen={h:'base' for h in baseindex}
    for k in ('graphics','weapons'):
        if k not in sources:continue
        if M['native_scan'][k]['magic_flags']:raise ValueError('Ressource signalée')
        for h in M['delta'][k]:
            if h in chosen and chosen[h]!='base' and M['entries'][chosen[h]][h]!=M['entries'][k][h]:raise ValueError('Conflit '+h)
            chosen[h]=k
    override=None
    if stock_dof is not None:
        if merge_dof or graphics or DOF_PROFILE_KEY in chosen:
            raise ValueError('Unexpected native overlap for stock DOF')
        if hashlib.sha256(stock_dof).hexdigest()!=DOF_STOCK_MERGED_SHA:
            raise ValueError('Stock DOF output hash mismatch')
        override=stock_dof;chosen[DOF_PROFILE_KEY]='stock_dof'
    if merge_dof:
        if chosen.get(DOF_PROFILE_KEY)!='graphics':raise ValueError('DOF merge requires pinned graphics profile')
        x,offset,length=indexes['graphics'][1][DOF_PROFILE_KEY]
        if x!=0 or length!=38270:raise ValueError('DOF profile record metadata mismatch')
        with sources['graphics'][1].open('rb') as f:
            f.seek(offset);override=merge_dof_profile(f.read(length))
    overrides={DOF_PROFILE_KEY:override} if override is not None else {}
    if blood_resource is not None:
        if BLOOD_KEY in chosen:raise ValueError('Unexpected native overlap for Blood')
        if len(blood_resource)!=BLOOD_RESOURCE_SIZE or hashlib.sha256(blood_resource).hexdigest()!=BLOOD_RESOURCE_SHA:
            raise ValueError('Blood resource output hash mismatch')
        chosen[BLOOD_KEY]='blood';overrides[BLOOD_KEY]=blood_resource
    viewmodel_report=None
    if viewmodel_targets is not None:
        # Full 240-target transaction, with verified stock sources and selected
        # weapon deltas. No replacement of unrelated weapon fields.
        view=runpy.run_path(str(HERE/'viewmodel.py'))
        if len(viewmodel_targets)!=240:raise ValueError('Viewmodel target coverage mismatch')
        if any(h in chosen and chosen[h]!='weapons' for h in viewmodel_targets):
            raise ValueError('Unexpected Viewmodel native overlap')
        weapon_keys={h for h in viewmodel_targets if chosen.get(h)=='weapons'}
        if len(weapon_keys)!=(60 if weapons else 0):
            raise ValueError('Viewmodel weapon overlap coverage mismatch')
        stock,stock_counts=view['read_stock_targets'](base,viewmodel_targets)
        if set(stock)!=set(viewmodel_targets):raise ValueError('Viewmodel stock coverage mismatch')
        if weapon_keys:
            with sources['weapons'][1].open('rb') as f:
                for h in sorted(weapon_keys):
                    flags,offset,length=indexes['weapons'][1][h]
                    if flags!=0 or not 0<length<=16*1024**2:raise ValueError('Viewmodel weapon record metadata '+h)
                    f.seek(offset);raw=f.read(length)
                    if len(raw)!=length or hashlib.sha256(raw).hexdigest()!=M['entries']['weapons'][h]:
                        raise ValueError('Viewmodel weapon payload mismatch '+h)
                    stock[h]=raw
        edited={}
        for h,(near,drive) in sorted(viewmodel_targets.items()):
            edited[h]=view['edit_fcb'](stock[h],near,drive)
        for h,raw in edited.items():
            chosen[h]='viewmodel';overrides[h]=raw
        viewmodel_report={'targets':len(edited),'stock_sources':stock_counts,'weapon_sources':len(weapon_keys),
                          'stock_selected':len(edited)-len(weapon_keys),
                          'fixed_targets':sum(near!=drive for near,drive in viewmodel_targets.values()),
                          'output_payload_aggregate_sha256':view['aggregate_payloads'](edited),
                          'staged':True,'game_effect_verified':False,'archive_precedence_verified':False}
    vehicle_report=None
    if vehicle_levels:
        vehicle=runpy.run_path(str(HERE/'vehicle_fov.py'))
        view=runpy.run_path(str(HERE/'viewmodel.py'))
        wanted=set().union(*(vehicle['KEYS'][kind] for kind in vehicle_levels))
        if wanted & chosen.keys():raise ValueError('Unresolved vehicle FOV native overlap')
        edits,vehicle_report=vehicle['read_and_edit'](base,vehicle_levels,view)
        if set(edits)!=wanted:raise ValueError('Vehicle FOV edit coverage')
        for h,raw in edits.items():
            chosen[h]='vehicle_fov';overrides[h]=raw
    sights_report=None
    if sharper_sights is not None:
        sights=runpy.run_path(str(HERE/'sight_restoration.py'))
        edited,sights_report=sights['prepare'](base,sharper_sights,chosen)
        for h,raw in edited.items():
            chosen[h]='sharper_sights';overrides[h]=raw
    detail_report=None
    if detail_mip0 or terrain_detail:
        detail=runpy.run_path(str(HERE/'material_detail.py'))
        edited,detail_report=detail['prepare'](base,chosen,detail_mip0,terrain_detail)
        chosen[detail['KEY']]='material_detail';overrides[detail['KEY']]=edited
    ads_report=None
    if ads_scales is not None:
        if viewmodel_targets is not None or vehicle_levels or weapons or graphics:
            raise ValueError('ADS stock staging must remain separate from FOV or bulk modules')
        ads=runpy.run_path(str(HERE/'ads_fov.py'))
        edited,ads_report=ads['prepare_stock'](base,chosen,*ads_scales)
        for h,raw in edited.items():
            chosen[h]='ads';overrides[h]=raw
    out.mkdir(); entries=[]
    with contextlib.ExitStack() as stack:
        files={k:stack.enter_context(p[1].open('rb')) for k,p in sources.items()}
        dest=stack.enter_context((out/'patch_hd.dat').open('xb'))
        for h,k in sorted(chosen.items()):
            new=dest.tell()
            if h in overrides:
                raw=overrides[h];x=0;length=len(raw);dest.write(raw)
            else:
                x,offset,length=indexes[k][1][h];f=files[k];f.seek(offset);remaining=length
                while remaining:
                    b=f.read(min(remaining,1024*1024))
                    if not b:raise EOFError(h)
                    dest.write(b);remaining-=len(b)
            dest.write(bytes((-dest.tell())%16));entries.append(struct.pack('<5I',int(h[:8],16),int(h[8:],16),x,new>>2,((new&3)<<30)|length))
    (out/'patch_hd.fat').write_bytes(struct.pack('<6I',0x46415432,9,platform,0,0,len(entries))+b''.join(entries)+bytes(8))
    _,check=index(out/'patch_hd.fat',out/'patch_hd.dat')
    if set(check)!=set(chosen):raise ValueError('Index reconstruit incorrect')
    # Verify each copied stored byte range against its source, including compressed originals.
    with contextlib.ExitStack() as st:
        fs={k:st.enter_context(p[1].open('rb')) for k,p in sources.items()}; dest=st.enter_context((out/'patch_hd.dat').open('rb'))
        for h,k in chosen.items():
            xx,oo,nn=check[h];dest.seek(oo)
            if h in overrides:
                raw=overrides[h]
                if (xx,nn)!=(0,len(raw)) or dest.read(nn)!=raw:raise ValueError('Override output mismatch '+h)
                continue
            x,o,n=indexes[k][1][h]
            if (x,n)!=(xx,nn):raise ValueError('Metadata mismatch '+h)
            fs[k].seek(o)
            while n:
                c=min(n,1024*1024)
                if fs[k].read(c)!=dest.read(c):raise ValueError('Payload mismatch '+h)
                n-=c
    report={'resources':len(chosen),'sha256':{x:sha(out/('patch_hd.'+x)) for x in ('fat','dat')},'modules':list(sources)}
    if override is not None:
        report['dof_merge']={'key':DOF_PROFILE_KEY,'source':'stock_patch' if stock_dof is not None else 'graphics','sha256':hashlib.sha256(override).hexdigest(),'changed_bytes':len(DOF_OFFSETS),'levels':list(DOF_LEVELS),'fields':list(DOF_FIELDS),'game_effect_verified':False}
    if blood_resource is not None:
        report['blood_resource']={'key':BLOOD_KEY,'sha256':BLOOD_RESOURCE_SHA,'bytes':BLOOD_RESOURCE_SIZE,'source_package':BLOOD_PACKAGE,'game_effect_verified':False,'scale_verified':False,'archive_precedence_verified':False}
    if viewmodel_report is not None:report['viewmodel']=viewmodel_report
    if vehicle_report is not None:report['vehicle_fov']=vehicle_report
    if sights_report is not None:report['sharper_sights']=sights_report
    if detail_report is not None:report['material_detail']=detail_report
    if ads_report is not None:report['ads']=ads_report
    return report

def golden(src,out):
    require(src,M['golden']); items=[x for x in G['packages'] if x['eligible']]
    # Rebuild the original container layout, preserve original package names and ParentDir.
    with src.open('rb') as f:
        prefix=f.read(7)
        if prefix!=b'IMCF\x04\x02\x00':raise ValueError('Golden Path header')
        name=b'Golden Path mod\x00'; header=prefix+name+struct.pack('<I',len(items)); off=len(header)+sum(len(x['name'].encode())+33 for x in items)
        for x in items:
            f.seek(x['offset']);b=f.read(x['size'])
            if hashlib.sha256(b).hexdigest()!=x['sha256']:raise ValueError(x['name'])
            header+=x['name'].encode()+b'\x00'+hashlib.md5(b).digest()+struct.pack('<QQ',off,len(b));off+=len(b)
        with out.open('xb') as dest:
            dest.write(header)
            for x in items:
                f.seek(x['offset']);dest.write(f.read(x['size']))
        if out.stat().st_size!=off:raise ValueError('Golden Path size mismatch')
        with out.open('rb') as dest:
            dest.seek(len(header))
            for x in items:
                if hashlib.sha256(dest.read(x['size'])).hexdigest()!=x['sha256']:raise ValueError('Golden output mismatch '+x['name'])
    return {'packages':len(items),'sha256':sha(out)}

def build(args):
    target=pathlib.Path(args.output).resolve()
    if target.exists():raise FileExistsError('Choisir un dossier de sortie inexistant')
    target.parent.mkdir(parents=True,exist_ok=True)
    stage=pathlib.Path(tempfile.mkdtemp(prefix='.fc4-build-',dir=target.parent));report={}
    try:
        report['native']=native(args.base,args.graphics,args.weapons,stage/'native')
        if args.golden or args.blood:
            mods=stage/'FCModInstaller_Staging'/'ModifiedFilesFC4';mods.mkdir(parents=True)
            if args.golden:report['golden']=golden(pathlib.Path(args.golden),mods/'_FC4_GoldenPath.bin')
            if args.blood:
                p=pathlib.Path(args.blood);require(p,M['blood']);shutil.copyfile(p,mods/'FC4 Blood Size Splatter.a3');report['blood']=M['blood']
        if args.reshade:shutil.copytree(HERE/'reshade',stage/'reshade')
        (stage/'build-report.json').write_text(json.dumps(report,indent=2),encoding='utf-8')
        stage.rename(target);return report
    except BaseException:
        shutil.rmtree(stage,ignore_errors=True);raise

def gui():
    import tkinter as tk
    from tkinter import filedialog,messagebox
    from types import SimpleNamespace
    root=tk.Tk();root.title('FC4 Enhanced — reconstruction locale');root.geometry('800x420')
    fields={}
    for i,(key,label,kind) in enumerate([('base','Jeu original (data_win32)','dir'),('graphics','Improved Graphics (data_win32) — facultatif','dir'),('weapons','Weapons & Attachments — facultatif','dir'),('golden','Golden Path .bin — facultatif','file'),('blood','Blood Size Splatter .a3 — facultatif','file'),('output','Nouveau dossier de sortie (inexistant)','out')]):
        tk.Label(root,text=label).grid(row=i*2,column=0,columnspan=2,sticky='w',padx=10);v=tk.StringVar();fields[key]=v;tk.Entry(root,textvariable=v,width=90).grid(row=i*2+1,column=0,padx=10)
        def pick(v=v,kind=kind):
            p=filedialog.askdirectory() if kind=='dir' else filedialog.asksaveasfilename() if kind=='out' else filedialog.askopenfilename()
            if p:v.set(p)
        tk.Button(root,text='Parcourir',command=pick).grid(row=i*2+1,column=1)
    rs=tk.BooleanVar(value=True);tk.Checkbutton(root,text='Ajouter les presets ReShade gratuits',variable=rs).grid(row=12,column=0,sticky='w',padx=10)
    def run():
        try:
            values={k:v.get().strip() or None for k,v in fields.items()};values['reshade']=rs.get()
            if not values['base'] or not values['output']:raise ValueError('Base et sortie obligatoires')
            result=build(SimpleNamespace(**values));messagebox.showinfo('Construction terminée',json.dumps(result,indent=2))
        except Exception as e:messagebox.showerror('Construction annulée',str(e))
    tk.Button(root,text='Reconstruire sans modifier le jeu',command=run).grid(row=13,column=0,pady=12);root.mainloop()
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--base');p.add_argument('--graphics');p.add_argument('--weapons');p.add_argument('--golden');p.add_argument('--blood');p.add_argument('--output');p.add_argument('--reshade',action='store_true');p.add_argument('--gui',action='store_true');a=p.parse_args()
    if a.gui:gui()
    elif not a.base or not a.output:p.error('--base et --output requis (ou --gui)')
    else:print(json.dumps(build(a),indent=2))
