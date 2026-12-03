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

    def test_avm1_export_and_member_candidate(self):
        import struct
        from feu_menu_sources import inspect_avm1
        def tag(kind,data):
            if len(data)<63:return struct.pack("<H",(kind<<6)|len(data))+data
            return struct.pack("<HI",(kind<<6)|63,len(data))+data
        def action(op,data):
            return bytes([op])+struct.pack("<H",len(data))+data
        pool=action(0x88,b"\x02\x00MethodFixture\0SaveFixture\0")
        push=action(0x96,b"\x08\x00")
        code=action(0x96,b"\x08\x01")+b"\x4e\x17"+action(0x96,b"\x00Send\0\x07\x03\0\0\0")+b"\x2d\x17\x00"
        # Anonymous DefineFunction2: empty name, zero args, register count/flags, code size.
        fun=action(0x8e,b"\0\0\0\0\0\0"+struct.pack("<H",len(code)))+code
        init=tag(59,b"\x01\x00"+pool+push+fun+b"\x4f\0")
        export=tag(56,b"\x01\x00\x01\x00__Packages.Fixture\0")
        body=b"\x08\x00\x00\x18\x01\x00"+init+export+b"\0\0"
        raw=b"UEF\x08"+struct.pack("<I",len(body)+8)+body
        result=inspect_avm1(raw)
        self.assertFalse(result["binding_verified"])
        self.assertEqual(result["action_errors"],[])
        cls=result["classes"][0];self.assertEqual(cls["export"],"__Packages.Fixture")
        self.assertEqual(result["exports"],[{"id":1,"name":"__Packages.Fixture"}])
        self.assertIn("MethodFixture",cls["top_level_references"])
        method=cls["methods"][0]
        self.assertEqual(method["member_name_candidate"],"MethodFixture")
        self.assertEqual(method["references"],["SaveFixture","Send"])
        self.assertEqual(method["member_access_candidates"],[{"offset":method["body_offset"]+5,"operation":"get_member","literal_member":"SaveFixture"}])
        self.assertEqual(method["fscommand2_sites"][0]["immediate_command_candidate"],"Send")
        self.assertEqual(method["fscommand2_sites"][0]["immediate_count_candidate"],3)
        self.assertFalse(method["fscommand2_sites"][0]["native_binding_verified"])
        self.assertEqual(method["body_bytes"],len(code))
        # Bad pool reference must be recorded as an error, not interpreted.
        bad=raw.replace(b"\x08\x01",b"\x08\xff",1)
        self.assertEqual(len(inspect_avm1(bad)["action_errors"]),1)
    def test_raw_bundle_without_lzo_and_partial_decode(self):
        import struct,json
        from feu_menu_sources import export_raw_bundle,inspect_raw_bundle,name_key,TARGETS
        raw=self.movie();compressed=b"synthetic compressed bytes"
        key=name_key(TARGETS[0]);a,h=int(key[:8],16),int(key[8:],16)
        header=struct.pack("<6I",0x46415432,9,0,0,0,1)
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp);root=p/"data_win32";root.mkdir()
            for archive,data,flags in (("common",raw,0),("patch",compressed,(len(raw)<<2)|1)):
                (root/(archive+".fat")).write_bytes(header+struct.pack("<5I",a,h,flags,1,len(data))+bytes(8))
                (root/(archive+".dat")).write_bytes(b"skip"+data)
            out=p/"records.zip";r=export_raw_bundle(p,out)
            self.assertEqual(len(r["records"]),2)
            self.assertEqual(r["records"][1]["compression"],1)
            self.assertFalse(r["archives"]["patch"]["dat_sha256_verified"])
            with zipfile.ZipFile(out) as z:
                self.assertEqual(z.read(r["records"][1]["member"]),compressed)
            with self.assertRaises(FileExistsError):export_raw_bundle(p,out)
            def decode(data,size):
                self.assertEqual(data,compressed);self.assertEqual(size,len(raw));return raw
            report,movies=inspect_raw_bundle(out,decode)
            self.assertEqual(len(movies),2);self.assertEqual(report["record_errors"],[])
            self.assertFalse(report["binding_verified"])
            def reject(data,size):raise ValueError("no decoder")
            report,movies=inspect_raw_bundle(out,reject)
            self.assertEqual(len(movies),1);self.assertEqual(len(report["record_errors"]),1)
            # A corrupt member must not be accepted, even when it has the same length.
            bad=p/"bad.zip"
            with zipfile.ZipFile(out) as src,zipfile.ZipFile(bad,"w") as dst:
                for name in src.namelist():
                    data=src.read(name)
                    if name==r["records"][0]["member"]:data=b"X"+data[1:]
                    dst.writestr(name,data)
            with self.assertRaisesRegex(ValueError,"hash mismatch"):inspect_raw_bundle(bad,decode)
    def test_widget_import_and_bundle(self):
        import struct
        from feu_menu_sources import inspect_movie,export_raw_bundle,inspect_raw_bundle,WIDGET_TARGETS
        payload=b"UI\\Common\\SidePanelLib.feu\0\x01\x00\x01\x00\x62\x00sidePanel_REF\0"
        tag=struct.pack("<H",(71<<6)|len(payload))+payload
        body=b"\x08\x00\x00\x18\x01\x00"+tag+b"\0\0"
        raw=b"UEF\x08"+struct.pack("<I",len(body)+8)+body
        _,report=inspect_movie(raw)
        self.assertEqual(report["imports"][0]["symbols"],[{"id":98,"name":"sidePanel_REF"}])
        self.assertEqual(report["imports"][0]["url"],"UI\\Common\\SidePanelLib.feu")
        broken=raw.replace(b"sidePanel_REF\0",b"sidePanel_REFX")
        with self.assertRaisesRegex(ValueError,"unterminated import"):inspect_movie(broken)
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp);movie=p.joinpath(*WIDGET_TARGETS[0].split("\\"))
            movie.parent.mkdir(parents=True);movie.write_bytes(raw)
            out=p/"widget.zip"
            manifest=export_raw_bundle(p,out,unpacked=True,widget_libraries=True)
            self.assertEqual(manifest["target_set"],"widget_libraries")
            self.assertEqual(len(manifest["records"]),1)
            self.assertEqual(len(manifest["missing_keys"]),3)
            with self.assertRaisesRegex(ValueError,"target set mismatch"):inspect_raw_bundle(out)
            report,movies=inspect_raw_bundle(out,widget_libraries=True)
            self.assertEqual(len(movies),1)
            self.assertEqual(report["movies"][0]["imports"][0]["symbols"][0]["name"],"sidePanel_REF")
    def test_raw_bundle_failure_cleanup(self):
        from feu_menu_sources import export_raw_bundle
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp);out=p/"out.zip"
            with self.assertRaises(OSError):export_raw_bundle(p,out)
            self.assertFalse(out.exists())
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
