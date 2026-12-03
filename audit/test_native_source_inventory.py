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

class FeuTests(unittest.TestCase):
    @staticmethod
    def movie(action=b"OptionsMenu\x00SetGameOption\x00",extra=b""):
        import struct
        # RECT with one bit per bound, frame rate/count, short action tag, End.
        body=b"\x08\x00\x00\x18\x01\x00"+struct.pack("<H",(12<<6)|len(action))+action+extra+b"\0\0"
        return b"UEF\x08"+struct.pack("<I",8+len(body))+body

    def test_known_keys(self):
        from feu_menu_sources import name_key
        self.assertEqual(name_key("actionmaps/inputactionmapcommon.xml"),"36a67ce0d3c22326")
        self.assertEqual(name_key(r"engine\settings\defaultgameconfig.xml"),"50c61851314582d5")
        self.assertEqual(name_key(r"ui\mainmenu\xfl\mainmenu\m_mainmenu_code.feu"),"f1efe88e16da4ee1")

    def test_movie_and_bounds(self):
        from feu_menu_sources import inspect_movie
        import struct
        raw=self.movie()
        out,info=inspect_movie(raw)
        self.assertEqual(out,b"FWS"+raw[3:])
        self.assertEqual([x["text"] for x in info["action_string_candidates"]],["OptionsMenu","SetGameOption"])
        self.assertFalse(info["binding_verified"])
        for bad in (raw[:-1],b"BAD"+raw[3:],raw[:3]+b"\x09"+raw[4:],
                    self.movie(extra=struct.pack("<H",(2<<6)|62))):
            with self.assertRaises(ValueError):
                inspect_movie(bad)

    def test_targeted_fat_and_patch_variants(self):
        from feu_menu_sources import collect,name_key,TARGETS
        import struct
        raw=self.movie()
        key=name_key(TARGETS[0])
        a,h=int(key[:8],16),int(key[8:],16)
        header=struct.pack("<6I",0x46415432,9,0,0,0,1)
        row=struct.pack("<5I",a,h,0,1,len(raw))
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)
            for archive in ("common","patch"):
                (p/(archive+".fat")).write_bytes(header+row+bytes(8))
                (p/(archive+".dat")).write_bytes(b"skip"+raw)
            report,movies=collect(p)
            self.assertEqual(len(movies),2)
            self.assertEqual({x["archive"] for x in report["movies"]},{"common","patch"})
            self.assertFalse(report["binding_verified"])
            self.assertEqual(len(report["missing_keys"]),len(TARGETS)-1)
            (p/"patch.fat").write_bytes(header+struct.pack("<5I",a,h,0,100,len(raw))+bytes(8))
            with self.assertRaises(ValueError):
                collect(p)

    def test_unpacked_and_inventory(self):
        from feu_menu_sources import collect as collect_feu,TARGETS
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)
            f=p.joinpath(*TARGETS[0].split("\\"))
            f.parent.mkdir(parents=True)
            f.write_bytes(self.movie())
            report,movies=collect_feu(p,unpacked=True)
            self.assertEqual(len(movies),1)
            out=p/"inventory.zip"
            report=collect([p],out)
            self.assertEqual(len(report["included_candidates"]),1)
            self.assertIn("native_ui_binary",report["included_candidates"][0]["categories"])

if __name__=="__main__":unittest.main()
