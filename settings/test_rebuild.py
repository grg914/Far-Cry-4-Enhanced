import hashlib,tempfile,unittest
from pathlib import Path
from unittest.mock import patch
from types import SimpleNamespace
from stage import parse,defaults
import rebuild

class GoldenSelectionTests(unittest.TestCase):
    def test_saved_manifest_dof_overlap(self):
        # Actual archived manifest evidence, not invented fixture IDs.
        names=['DOF Remover FC4.a3']
        self.assertFalse(rebuild.cross_archive_overlap(parse('dof_remover=on'),names)['blocking_candidates'])
        s=parse('dof_remover=on\nimproved_graphics=on')
        report=rebuild.cross_archive_overlap(s,names)
        self.assertFalse(report['semantic_compatibility_verified'])
        self.assertEqual(len(report['blocking_candidates']),1)
        match=report['blocking_candidates'][0]
        self.assertEqual((match['key'],match['native_source'],match['mapping']),
                         ('5c8ccadf9d542a47','graphics','hex_filename_candidate'))
        self.assertFalse(match['same_audited_digest'])
        with tempfile.TemporaryDirectory() as tmp:
            out=Path(tmp)/'output'
            args=SimpleNamespace(base='unused',graphics='unused',weapons=None,blood=None,golden='unused',output=out)
            with patch.object(rebuild.b,'native',return_value={'dof_merge':{'game_effect_verified':False}}) as build,patch.object(rebuild,'selected_golden',return_value=0) as golden:
                result=rebuild.rebuild(s,args)
                self.assertTrue(build.call_args.kwargs['merge_dof'])
                self.assertEqual(golden.call_args.kwargs['consume'],(rebuild.b.DOF_PACKAGE,))
                self.assertEqual(result['golden_count'],0)
                self.assertFalse(result['cross_archive_overlap']['blocking_candidates'])
                self.assertEqual(len(result['cross_archive_overlap']['resolved_in_staging_only']),1)
                self.assertFalse(result['cross_archive_overlap']['semantic_compatibility_verified'])
            self.assertTrue(out.exists())
            # Any change to the pinned manifest evidence must fail before output.
            args.output=Path(tmp)/'changed'
            match['native_sha256']='changed'
            with patch.object(rebuild,'cross_archive_overlap',return_value=report),patch.object(rebuild.b,'native') as build:
                with self.assertRaisesRegex(ValueError,'DOF merge evidence mismatch'):
                    rebuild.rebuild(s,args)
                build.assert_not_called()
            self.assertFalse(args.output.exists())
    def test_pinned_dof_edit_and_consumed_package(self):
        import re
        b=rebuild.b
        raw=('<Profile><Post>'+''.join('<quality id="'+level+'" CinematicDepthOfField="1" GameDepthOfField="1" Other="1"/>' for level in b.DOF_LEVELS)+'</Post></Profile>').encode()
        expected=raw.replace(b'DepthOfField="1"',b'DepthOfField="0"')
        offsets=tuple(m.end()-2 for m in re.finditer(rb'DepthOfField="1"',raw))
        digest=lambda x:hashlib.sha256(x).hexdigest()
        with patch.object(b,'DOF_GRAPHICS_SHA',digest(raw)),patch.object(b,'DOF_MERGED_SHA',digest(expected)),patch.object(b,'DOF_OFFSETS',offsets):
            self.assertEqual(b.merge_dof_profile(raw),expected)
            self.assertEqual(sum(x!=y for x,y in zip(raw,expected)),10)
            with self.assertRaisesRegex(ValueError,'source hash mismatch'):b.merge_dof_profile(raw+b' ')
            with patch.object(b,'DOF_MERGED_SHA','wrong'):
                with self.assertRaisesRegex(ValueError,'verification failed'):b.merge_dof_profile(raw)
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);src=root/'golden.bin';src.write_bytes(b'ab');out=root/'out';out.mkdir()
            packages=[dict(name=b.DOF_PACKAGE,eligible=True,offset=0,size=1,sha256=digest(b'a'),files=[]),
                      dict(name='other.a3',eligible=True,offset=1,size=1,sha256=digest(b'b'),files=[])]
            with patch.object(b,'G',{'packages':packages}),patch.object(b,'require') as verify,patch.object(b,'DOF_PACKAGE_SHA',digest(b'a')):
                self.assertEqual(rebuild.selected_golden(src,[b.DOF_PACKAGE,'other.a3'],out,consume=(b.DOF_PACKAGE,)),1)
                verify.assert_called_once()
                self.assertFalse((out/b.DOF_PACKAGE).exists())
                self.assertEqual((out/'other.a3').read_bytes(),b'b')
    def test_stock_dof_reconstruction_and_native_archive(self):
        import io,zipfile,re,struct
        b=rebuild.b
        raw=('<Profile><Post>'+''.join('<quality id="'+level+'" CinematicDepthOfField="1" GameDepthOfField="1" Other="1"/>' for level in b.DOF_LEVELS)+'</Post></Profile>').encode()
        expected=raw.replace(b'DepthOfField="1"',b'DepthOfField="0"')
        mod=b'<!--modified-->\r\n'+raw
        archive=io.BytesIO()
        with zipfile.ZipFile(archive,'w') as z:
            z.writestr('5C8CCADF9D542A47.Profile.xml',mod)
            z.writestr('info.xml','<info/>')
        package=archive.getvalue()
        digest=lambda x:hashlib.sha256(x).hexdigest()
        offsets=tuple(m.end()-2 for m in re.finditer(rb'DepthOfField="1"',raw))
        with patch.multiple(b,DOF_PACKAGE_SHA=digest(package),DOF_RESOURCE_SHA=digest(mod),DOF_RESOURCE_SIZE=len(mod),
                            DOF_STOCK_SHA=digest(raw),DOF_STOCK_MERGED_SHA=digest(expected),
                            DOF_STOCK_RESTORE=((0,1,0,()),),DOF_OFFSETS=offsets):
            self.assertEqual(b.restore_stock_dof_profile(package),expected)
            with self.assertRaisesRegex(ValueError,'package source hash mismatch'):b.restore_stock_dof_profile(package+b'x')
            with patch.object(b,'DOF_STOCK_SHA','wrong'):
                with self.assertRaisesRegex(ValueError,'source hash mismatch'):b.restore_stock_dof_profile(package)
            with tempfile.TemporaryDirectory() as tmp:
                root=Path(tmp);base=root/'base';base.mkdir()
                fat=struct.pack('<6I',0x46415432,9,0,0,0,1)+struct.pack('<5I',1,2,0,0,3)+bytes(8)
                payload=b'abc'+bytes(13)
                (base/'patch_hd.fat').write_bytes(fat);(base/'patch_hd.dat').write_bytes(payload)
                manifest={'sources':{'base':{'fat':digest(fat),'dat':digest(payload)}}}
                with patch.object(b,'M',manifest):
                    result=b.native(base,None,None,root/'out',stock_dof=expected)
                    self.assertEqual(result['resources'],2)
                    self.assertEqual(result['dof_merge']['source'],'stock_patch')
                    _,index=b.index(root/'out'/'patch_hd.fat',root/'out'/'patch_hd.dat')
                    with (root/'out'/'patch_hd.dat').open('rb') as f:
                        for key,value in [('0000000100000002',b'abc'),(b.DOF_PROFILE_KEY,expected)]:
                            flags,offset,length=index[key];f.seek(offset)
                            self.assertEqual((flags,length,f.read(length)),(0,len(value),value))
                    with self.assertRaisesRegex(ValueError,'output hash mismatch'):
                        b.native(base,None,None,root/'bad',stock_dof=expected+b'x')
                    self.assertFalse((root/'bad').exists())
    def test_stock_dof_rebuild_consumes_package(self):
        b=rebuild.b
        s=parse('dof_remover=on')
        def consume(src,names,out,*,consume,consumed):
            self.assertEqual(consume,(b.DOF_PACKAGE,))
            consumed[b.DOF_PACKAGE]=b'package'
            return 0
        with tempfile.TemporaryDirectory() as tmp:
            args=SimpleNamespace(base='unused',graphics=None,weapons=None,blood=None,golden='unused',output=Path(tmp)/'out')
            with patch.object(rebuild,'selected_golden',side_effect=consume),patch.object(b,'restore_stock_dof_profile',return_value=b'profile') as restore,patch.object(b,'native',return_value={}) as build:
                result=rebuild.rebuild(s,args)
                restore.assert_called_once_with(b'package')
                self.assertEqual(build.call_args.kwargs,{'stock_dof':b'profile'})
                self.assertEqual(result['dof_package_consumed'],b.DOF_PACKAGE)
                self.assertEqual(result['golden_count'],0)
    def test_saved_manifest_e3_and_indirect(self):
        s=parse('improved_graphics=on\nweapons=on\ne3_lighting=on\nviewmodel_fov=90\nblood=on')
        report=rebuild.cross_archive_overlap(s,['E3 2014 Lighting.a3','Selectable Viewmodel FOV.a3'])
        self.assertEqual(len(report['matches']),9)
        self.assertTrue(all(m['same_audited_digest'] for m in report['matches']))
        self.assertFalse(report['blocking_candidates'])
        self.assertTrue(any(m['path'].endswith('.managers.fcb') for m in report['unmapped_resources']))
        self.assertTrue(any(m['path']=='info_replace.xml' for m in report['indirect_metadata']))
        self.assertFalse(report['blood_not_inspected'])
        self.assertEqual(report['blood_resource']['key'],'0c897afb2f2f549b')
        self.assertFalse(report['blood_resource']['native_manifest_collision'])
        self.assertFalse(report['engine_precedence_verified'])
    def test_blood_pinned_resource_and_native_output(self):
        import io,zipfile,struct
        b=rebuild.b;raw=b'new-decal';digest=lambda x:hashlib.sha256(x).hexdigest()
        archive=io.BytesIO()
        with zipfile.ZipFile(archive,'w') as z:
            for name in ('generated/','generated/databases/','generated/databases/generic/','info.xml','1.jpg'):
                z.writestr(name,b'')
            z.writestr(b.BLOOD_PATH,raw)
        package=archive.getvalue()
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);src=root/'blood.a3';src.write_bytes(package);base=root/'base';base.mkdir()
            fat=struct.pack('<6I',0x46415432,9,0,0,0,1)+struct.pack('<5I',1,2,0,0,3)+bytes(8)
            payload=b'abc'+bytes(13)
            (base/'patch_hd.fat').write_bytes(fat);(base/'patch_hd.dat').write_bytes(payload)
            manifest={'blood':digest(package),'sources':{'base':{'fat':digest(fat),'dat':digest(payload)}}}
            with patch.multiple(b,M=manifest,BLOOD_PACKAGE_SIZE=len(package),BLOOD_RESOURCE_SIZE=len(raw),BLOOD_RESOURCE_SHA=digest(raw)):
                self.assertEqual(b.read_blood_resource(src),raw)
                report=b.native(base,None,None,root/'out',blood_resource=raw)
                self.assertEqual(report['resources'],2)
                self.assertFalse(report['blood_resource']['scale_verified'])
                _,index=b.index(root/'out'/'patch_hd.fat',root/'out'/'patch_hd.dat')
                with (root/'out'/'patch_hd.dat').open('rb') as f:
                    for key,value in [('0000000100000002',b'abc'),(b.BLOOD_KEY,raw)]:
                        flags,offset,length=index[key];f.seek(offset)
                        self.assertEqual((flags,length,f.read(length)),(0,len(value),value))
                with self.assertRaisesRegex(ValueError,'Blood resource output hash mismatch'):
                    b.native(base,None,None,root/'bad',blood_resource=raw+b'x')
                self.assertFalse((root/'bad').exists())
                src.write_bytes(package+b'x')
                with self.assertRaisesRegex(ValueError,'Blood package source hash mismatch'):b.read_blood_resource(src)
    def test_blood_overlap_and_consumed_rebuild(self):
        b=rebuild.b;s=parse('blood=on')
        self.assertFalse(rebuild.cross_archive_overlap(s,[])['blood_resource']['native_manifest_collision'])
        manifest={**b.M,'entries':{**b.M['entries'],'base':{**b.M['entries']['base'],b.BLOOD_KEY:'unknown'}}}
        with patch.object(b,'M',manifest):
            with self.assertRaisesRegex(ValueError,'Unexpected native overlap for Blood'):rebuild.cross_archive_overlap(s,[])
        pkg={'name':'other.a3','eligible':True,'files':[{'path':b.BLOOD_PATH,'sha256':'unknown'}]}
        with patch.object(b,'G',{'packages':[pkg]}):
            with self.assertRaisesRegex(ValueError,'Additional package may override selected Blood'):rebuild.cross_archive_overlap(s,['other.a3'])
        with tempfile.TemporaryDirectory() as tmp:
            args=SimpleNamespace(base='unused',graphics=None,weapons=None,blood='unused.a3',golden=None,output=Path(tmp)/'out')
            with patch.object(b,'read_blood_resource',return_value=b'raw') as read,patch.object(b,'native',return_value={}) as build:
                result=rebuild.rebuild(s,args)
                read.assert_called_once_with('unused.a3')
                self.assertEqual(build.call_args.kwargs,{'blood_resource':b'raw'})
                self.assertEqual(result['blood_package_consumed'],b.BLOOD_PACKAGE)
                self.assertFalse((args.output/'packages').exists())
    def test_viewmodel_overlap_blocks_atomic_output(self):
        b=rebuild.b;v=rebuild.view;s=parse('viewmodel_fov=95\nweapons=on')
        overlap_key=next(iter(b.M['delta']['weapons']))
        def inspect(src,names,out,*,consume,consumed):
            self.assertIn(v.PACKAGE,consume)
            consumed[v.PACKAGE]=b'package'
            return 0
        with tempfile.TemporaryDirectory() as tmp:
            args=SimpleNamespace(base='unused',graphics=None,weapons='unused',blood=None,golden='unused',output=Path(tmp)/'out')
            with patch.object(rebuild,'selected_golden',side_effect=inspect),patch.object(v,'targets',return_value={overlap_key:(95,95)}),patch.object(b,'native') as build:
                with self.assertRaisesRegex(ValueError,'Unresolved Viewmodel FOV archive overlap'):
                    rebuild.rebuild(s,args)
                build.assert_not_called()
            self.assertFalse(args.output.exists())
            self.assertEqual(list(Path(tmp).iterdir()),[])
    def test_viewmodel_fcb_selective_edit(self):
        import struct
        v=rebuild.view
        u=lambda x:struct.pack('<I',x)
        f=lambda x:struct.pack('<f',x)
        def obj(name,fields,children=()):
            return bytes([len(children)])+u(name)+bytes([len(fields)])+b''.join(u(k)+bytes([len(raw)])+raw for k,raw in fields)+b''.join(children)
        a,b=v.PAIRS
        raw=b'nbCF\x02\x00\x00\x00'+u(2)+u(3)+obj(1,[(7,b'unchanged')],[
            obj(a[0],[(a[1],f(65))]),obj(b[0],[(b[1],f(70))])])
        layout=v.fcb_layout(raw)
        expected=raw.replace(f(65),f(95)).replace(f(70),f(100))
        self.assertEqual(v.edit_fcb(raw,95,100),expected)
        self.assertEqual(v.fcb_layout(expected),layout)
        self.assertEqual(v.edit_fcb(expected,95,100),expected)
        for invalid in (raw+b'x',raw[:-1],raw[:16]+b'\xfe'+raw[17:]):
            with self.assertRaises(ValueError):v.edit_fcb(invalid,95,100)
        with self.assertRaises(ValueError):v.edit_fcb(raw,74,100)
        with self.assertRaisesRegex(ValueError,'source hash mismatch'):v.targets(b'wrong',95,lambda p:p)
    def test_viewmodel_fixed_metadata_contract(self):
        import xml.etree.ElementTree as ET
        v=rebuild.view
        info=ET.Element('Package');options=ET.SubElement(info,'Options')
        option=ET.SubElement(options,'Option',ID='WpnFOV')
        for value in v.LEVELS:ET.SubElement(option,'option',value=str(value))
        replace=ET.Element('PackageReplace');group=ET.SubElement(replace,'Replaces')
        for n in range(240):
            r=ET.SubElement(group,'Replace',RequiredFile='entityarchetypeslibrary\\'+str(n)+'.ark.fcb')
            for i,(a,b) in enumerate(v.PAIRS):
                o=ET.SubElement(r,'object',hash=f'{a:08X}',name=v.NAMES[i][0])
                f=ET.SubElement(o,'field',hash=f'{b:08X}',name=v.NAMES[i][1],type='BinHex' if n<3 else 'Float32')
                f.text=('0000B442','0000C842')[i] if n<3 else '{WpnFOV}'
                if n<3:f.set('value-Float32',str((90,100)[i]))
        parse=lambda: v.parse_metadata(ET.tostring(info),ET.tostring(replace),95,lambda p:p)
        targets=parse()
        self.assertEqual(sum(x==(90,100) for x in targets.values()),3)
        self.assertEqual(sum(x==(95,95) for x in targets.values()),237)
        group[0][0][0].set('value-Float32','95')
        with self.assertRaisesRegex(ValueError,'Viewmodel value mismatch'):parse()
    def test_viewmodel_compact_reference_safety(self):
        import struct
        v=rebuild.view;u=lambda x:struct.pack('<I',x);f=lambda x:struct.pack('<f',x)
        a,b=v.PAIRS
        def obj(name,fields,children=()):
            return bytes([len(children)])+u(name)+bytes([len(fields)])+b''.join(u(k)+payload for k,payload in fields)+b''.join(children)
        field=lambda x:bytes([len(x)])+x
        header=lambda count,fields:b'nbCF\x02\x00\x00\x00'+u(count)+u(fields)
        near=obj(a[0],[(a[1],field(f(65)))])
        drive=obj(b[0],[(b[1],field(f(70)))])
        foreign=obj(5,[(6,field(b'unchanged'))])
        ref=lambda n:b'\xfe'+u(n)
        # Object reference to unrelated leaf is safe, exact header retained.
        raw=header(4,3)+obj(1,[],[near,drive,foreign,ref(3)])
        out=v.edit_fcb(raw,95,100)
        self.assertEqual(out,raw.replace(f(65),f(95)).replace(f(70),f(100)))
        self.assertEqual(v.fcb_layout(out),v.fcb_layout(raw))
        shared=header(4,3)+obj(1,[],[near,drive,foreign,ref(1)])
        with self.assertRaisesRegex(ValueError,'shared FOV object'):v.edit_fcb(shared,95,100)
        # A backward field reference points to the target field length token.
        # Compute distance from layout of prefix; do not duplicate the target.
        pref=header(4,3)+obj(1,[],[near,drive,obj(5,[(6,ref(0))])])
        at=pref.index(f(65))-1;pos=len(pref)-5
        aliased=pref[:pos]+ref(pos-at)
        with self.assertRaisesRegex(ValueError,'shared FOV value'):v.edit_fcb(aliased,95,100)
        with self.assertRaises(ValueError):v.edit_fcb(raw[:-4]+u(999),95,100)
    def test_full_viewmodel_selected_rebuild(self):
        v=rebuild.view;b=rebuild.b;s=parse('viewmodel_fov=95\nweapons=on')
        weapon_keys=set(b.M['delta']['weapons'][:60])
        targets={h:(95,95) for h in weapon_keys}
        for i in range(240):
            h=f'{i:016x}'
            if len(targets)==240:break
            if all(h not in b.M['entries'][k] for k in ('base','weapons','graphics')):targets[h]=(95,95)
        self.assertEqual(len(targets),240)
        def consume(src,names,out,*,consume,consumed):
            self.assertEqual(consume,(v.PACKAGE,))
            consumed[v.PACKAGE]=b'package'
            return 0
        with tempfile.TemporaryDirectory() as tmp:
            args=SimpleNamespace(base='unused',graphics=None,weapons='unused',blood=None,golden='unused',output=Path(tmp)/'out')
            with patch.object(rebuild,'selected_golden',side_effect=consume),patch.object(v,'targets',return_value=targets),patch.object(b,'native',return_value={'viewmodel':{'staged':True}}) as native:
                report=rebuild.rebuild(s,args)
                self.assertEqual(native.call_args.kwargs['viewmodel_targets'],targets)
                self.assertTrue(report['viewmodel']['staged'])
                self.assertFalse(report['viewmodel']['applied'])
                self.assertEqual(report['golden_count'],0)
                self.assertFalse((args.output/'packages'/v.PACKAGE).exists())
    def test_viewmodel_pinned_map_and_no_golden(self):
        v=rebuild.view;b=rebuild.b
        targets=v.pinned_targets(95)
        self.assertEqual(len(targets),240)
        self.assertEqual(sum(x==(90,100) for x in targets.values()),3)
        self.assertEqual(sum(x==(95,95) for x in targets.values()),237)
        overlaps=v.native_overlaps(targets,b.M,['base','graphics','weapons'])
        self.assertEqual({k:len(x) for k,x in overlaps.items()},{'base':0,'graphics':0,'weapons':60})
        with tempfile.TemporaryDirectory() as tmp:
            args=SimpleNamespace(base='unused',graphics=None,weapons=None,blood=None,golden=None,output=Path(tmp)/'out')
            with patch.object(rebuild,'selected_golden') as golden,patch.object(b,'native',return_value={'viewmodel':{'staged':True}}) as native:
                report=rebuild.rebuild(parse('viewmodel_fov=95'),args)
                golden.assert_not_called()
                self.assertEqual(native.call_args.kwargs['viewmodel_targets'],targets)
                self.assertTrue(report['viewmodel']['staged'])
                self.assertFalse(report['viewmodel']['package_consumed'])
                self.assertFalse((args.output/'packages').exists())
    def test_shared_conflict_domain_and_single_verification(self):
        def pkg(name,offset,data,digest):
            return dict(name=name,eligible=True,offset=offset,size=len(data),
                        sha256=hashlib.sha256(data).hexdigest(),
                        files=[dict(path="graphics/example.bin",sha256=digest)])
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);src=root/"golden.bin";src.write_bytes(b"ab")
            out=root/"out";out.mkdir()
            packages=[pkg("one.a3",0,b"a","one"),pkg("two.a3",1,b"b","two")]
            with patch.object(rebuild.b,"G",{"packages":packages}),patch.object(rebuild.b,"require") as verify:
                with self.assertRaisesRegex(ValueError,"direct path conflict"):
                    rebuild.selected_golden(src,["one.a3","two.a3"],out)
                self.assertEqual(list(out.iterdir()),[])
                verify.assert_called_once()
                verify.reset_mock()
                packages[1]["files"][0]["sha256"]="one"
                self.assertEqual(rebuild.selected_golden(src,["one.a3","two.a3"],out),2)
                verify.assert_called_once()
                self.assertEqual((out/"one.a3").read_bytes(),b"a")
                self.assertEqual((out/"two.a3").read_bytes(),b"b")
                with self.assertRaisesRegex(ValueError,"duplicate package"):
                    rebuild.selected_golden(src,["one.a3","one.a3"],out)
                with self.assertRaises(FileExistsError):
                    rebuild.selected_golden(src,["one.a3"],out)
if __name__=="__main__":unittest.main()


class ExperimentalAdsSelectionTests(unittest.TestCase):
    def test_opt_in_and_temporal_refusal(self):
        with tempfile.TemporaryDirectory() as tmp:
            args=SimpleNamespace(base=Path(tmp)/'game'/'data_win32',graphics=None, weapons=None,
                                 blood=None,golden=None,output=Path(tmp)/'out',
                                 experimental_ads=True,ads_scene_pct=110,ads_weapon_pct=100)
            with patch.object(rebuild.b,'native',return_value={'ads':{'changed':1}}) as build:
                result=rebuild.rebuild(parse('ads_mode=custom\nads_scale_pct=150'),args)
                self.assertEqual(build.call_args.kwargs['ads_scales'],(110,100,150))
                self.assertEqual(result['native']['ads']['changed'],1)
            args.output=Path(tmp)/'refused'
            with patch.object(rebuild.b,'native') as build:
                for request in ('upscaler=quality_m','viewmodel_fov=95'):
                    with self.assertRaises(ValueError):
                        rebuild.rebuild(parse(request),args)
                args.experimental_ads=False
                with self.assertRaisesRegex(ValueError,'require --experimental-ads'):
                    rebuild.rebuild(parse(''),args)
                build.assert_not_called()
            self.assertFalse(args.output.exists())
