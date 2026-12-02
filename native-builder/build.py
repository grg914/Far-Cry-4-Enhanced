#!/usr/bin/env python3
"""Offline, hash-pinned builder. No network, no subprocess, no game writes."""
import argparse, hashlib, json, pathlib, struct, shutil, tempfile, contextlib, os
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

def native(base,graphics,weapons,out):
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
    out.mkdir(); entries=[]
    with contextlib.ExitStack() as stack:
        files={k:stack.enter_context(p[1].open('rb')) for k,p in sources.items()}
        dest=stack.enter_context((out/'patch_hd.dat').open('xb'))
        for h,k in sorted(chosen.items()):
            x,offset,length=indexes[k][1][h]; f=files[k];f.seek(offset);new=dest.tell();remaining=length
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
            x,o,n=indexes[k][1][h];xx,oo,nn=check[h]
            if (x,n)!=(xx,nn):raise ValueError('Metadata mismatch '+h)
            fs[k].seek(o);dest.seek(oo)
            while n:
                c=min(n,1024*1024)
                if fs[k].read(c)!=dest.read(c):raise ValueError('Payload mismatch '+h)
                n-=c
    return {'resources':len(chosen),'sha256':{x:sha(out/('patch_hd.'+x)) for x in ('fat','dat')},'modules':list(sources)}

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
