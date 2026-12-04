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
        # Bypass the parser only to inspect raw manifest evidence independently.
        s={**defaults(),'dof_remover':'on','improved_graphics':'on'}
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
            with patch.object(rebuild.b,'native') as build:
                with self.assertRaisesRegex(ValueError,'Unresolved cross-archive resource overlap'):
                    rebuild.rebuild(s,args)
                build.assert_not_called()
            self.assertFalse(out.exists())
    def test_saved_manifest_e3_and_indirect(self):
        s=parse('improved_graphics=on\nweapons=on\ne3_lighting=on\nviewmodel_fov=90\nblood=on')
        report=rebuild.cross_archive_overlap(s,['E3 2014 Lighting.a3','Selectable Viewmodel FOV.a3'])
        self.assertEqual(len(report['matches']),9)
        self.assertTrue(all(m['same_audited_digest'] for m in report['matches']))
        self.assertFalse(report['blocking_candidates'])
        self.assertTrue(any(m['path'].endswith('.managers.fcb') for m in report['unmapped_resources']))
        self.assertTrue(any(m['path']=='info_replace.xml' for m in report['indirect_metadata']))
        self.assertTrue(report['blood_not_inspected'])
        self.assertFalse(report['engine_precedence_verified'])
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
