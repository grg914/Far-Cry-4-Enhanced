import tempfile,unittest,zipfile
from pathlib import Path
from native_source_inventory import collect
class SourceTests(unittest.TestCase):
    def test_bounded_inventory(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp);root=p/"unpacked";(root/"gfx").mkdir(parents=True);(root/"weapons").mkdir()
            (root/"gfx/options.gfx").write_bytes(b"GFX example")
            (root/"gfx/options.lua").write_text("GetGameOption('FOVScaleFactor')")
            (root/"weapons/rifle.xml").write_text("<a AimSensitivity='1.0'/>")
            (root/"weapons/GamerProfile.xml").write_text("AimSensitivity")
            (root/"weapons/irrelevant.xml").write_text("<damage/>")
            out=p/"inventory.zip";r=collect([root],out)
            self.assertEqual(len(r["included_candidates"]),3)
            with zipfile.ZipFile(out) as z:self.assertEqual(z.namelist(),["native-source-inventory.json"])
            out=p/"sources.zip";collect([root],out,True)
            with zipfile.ZipFile(out) as z:self.assertEqual(len(z.namelist()),4)
if __name__=="__main__":unittest.main()
