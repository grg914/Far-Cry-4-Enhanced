import os,tempfile,unittest,zipfile
from pathlib import Path
from unittest.mock import patch
import full_validation as v
from subresolution_experiment import parse_profile
from test_subresolution_experiment import PROFILE

class ValidationTests(unittest.TestCase):
    def test_focused(self):
        phases,meta=v.build_focused(PROFILE)
        self.assertEqual(tuple(phases),(v.FOCUSED,));self.assertEqual(meta["internal_request"],[2560,1440])
        _,r,q=parse_profile(phases[v.FOCUSED]);self.assertEqual(r.get("AntiAliasingMode"),"0")
        self.assertEqual(r.get("EnableSubResolution"),"1");self.assertEqual(r.get("SubResolutionX"),"2560")
        self.assertEqual(r.get("FOVScaleFactor"),"1.5");self.assertEqual(q.get("ResolutionX"),"1280")
    def test_dense_rejects_nonfocused(self):
        with self.assertRaisesRegex(ValueError,"requires focused"):
            v.campaign(Path("."),Path("not-opened"),Path("not-created"),10,dense_surface=True)
    @patch("full_validation.ds.require_closed")
    @patch("full_validation.ds.install")
    @patch("full_validation.ds.uninstall",return_value={"retained":[]})
    @patch("full_validation.run_phase",return_value={"report_exists":False})
    def test_dense_focused_single_phase(self,run,uninstall,install,closed):
        import json
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);p=root/"GamerProfile.xml";p.write_bytes(PROFILE)
            out=root/"out";dest=v.campaign(root,p,out,10,ask=lambda _:"y",focused=True,dense_surface=True,allow_unsafe_subresolution=True)
            self.assertEqual(p.read_bytes(),PROFILE)
            self.assertEqual(run.call_count,1)
            self.assertTrue(run.call_args.kwargs["dense_surface"])
            with zipfile.ZipFile(dest) as z:
                summary=json.loads(z.read("summary.json"))
                self.assertTrue(summary["dense_surface_requested"])
                self.assertTrue(summary["profile_restored"])
                self.assertEqual(list(summary["phases"]),[v.FOCUSED])
                self.assertFalse(summary["activation_allowed"])
    def test_focused_quarantine_before_install(self):
        with self.assertRaisesRegex(ValueError,"quarantined"):
            v.campaign(Path("."),Path("not-opened"),Path("not-created"),10,focused=True)
    @patch("full_validation.ds.require_closed")
    @patch("full_validation.ds.install")
    @patch("full_validation.ds.uninstall",return_value={"retained":[]})
    @patch("full_validation.run_phase",return_value={"report_exists":False})
    def test_default_skips_root_subresolution(self,run,uninstall,install,closed):
        import json
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);p=root/"GamerProfile.xml";p.write_bytes(PROFILE)
            dest=v.campaign(root,p,root/"out",10,ask=lambda _:"y")
            with zipfile.ZipFile(dest) as z:summary=json.loads(z.read("summary.json"))
            self.assertNotIn("main_root_subresolution",summary["phases"])
            self.assertTrue(summary["requests"]["root_subresolution_quarantined"])
            self.assertEqual(run.call_count,9)
            self.assertEqual(p.read_bytes(),PROFILE)
    def test_spatial_preview_requires_focused_and_quarantine_opt_in(self):
        for kwargs,reason in (({"spatial_preview":True},"requires focused"),
                              ({"spatial_preview":True,"focused":True},"quarantined")):
            with self.assertRaisesRegex(ValueError,reason):
                v.campaign(Path("."),Path("not-opened"),Path("not-created"),10,**kwargs)
    @patch("full_validation.ds.require_closed")
    @patch("full_validation.ds.install")
    @patch("full_validation.ds.uninstall",return_value={"retained":[]})
    @patch("full_validation.run_phase",return_value={"report_exists":False})
    def test_spatial_preview_never_inherited(self,run,uninstall,install,closed):
        import json
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);p=root/"GamerProfile.xml";p.write_bytes(PROFILE)
            for explicit,inherited in ((False,"1"),(True,"0")):
                with patch.dict(os.environ,{"FC4_ENHANCED_SPATIAL_PREVIEW":inherited}):
                    dest=v.campaign(root,p,root/("preview-"+str(explicit)),10,ask=lambda _:"y",
                                    focused=True,allow_unsafe_subresolution=True,spatial_preview=explicit)
                    self.assertEqual(os.environ["FC4_ENHANCED_SPATIAL_PREVIEW"],inherited)
                with zipfile.ZipFile(dest) as z:summary=json.loads(z.read("summary.json"))
                self.assertIs(summary["spatial_preview_requested"],explicit)
                self.assertIs(run.call_args.kwargs["spatial_preview"],explicit)
                self.assertTrue(summary["profile_restored"])
                self.assertEqual(p.read_bytes(),PROFILE)
    def test_phases(self):
        phases,meta=v.build_phases(PROFILE)
        self.assertEqual(tuple(phases),v.PHASES)
        self.assertEqual(meta["internal_request"],[2560,1440])
        for name in v.PHASES[:5]:self.assertEqual(phases[name],PROFILE)
        for name,raw in phases.items():
            _,r,q=parse_profile(raw)
            self.assertEqual(r.get("ResolutionX"),"3840")
            self.assertEqual(r.get("AntiAliasingMode"),"0" if name=="main_aa_off" else "6")
            self.assertEqual(r.get("FOVScaleFactor"),"1.75" if name=="main_fov_175" else "1.5")
            self.assertEqual(q.get("ResolutionX"),"2560" if name=="main_quality_resolution" else "1280")
            self.assertEqual(r.get("SubResolutionX"),"2560" if name=="main_root_subresolution" else None)
    @patch("full_validation.ds.require_closed")
    def test_recovery_zip_excludes_profile(self,closed):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"GamerProfile.xml";p.write_bytes(PROFILE)
            out=Path(tmp)/"out";out.mkdir()
            backup=out/"original.GamerProfile.xml";backup.write_bytes(PROFILE)
            v.replace_profile(p,v.build_phases(PROFILE)[0]["main_aa_off"])
            with self.assertRaises(ValueError):v.recover_profile(p,backup,"wrong")
            v.recover_profile(p,backup,v.digest(PROFILE))
            self.assertEqual(p.read_bytes(),PROFILE)
            (out/"main_baseline").mkdir()
            (out/"main_baseline"/"report.json").write_text("{}")
            z=v.package(out,{"schema":1})
            with zipfile.ZipFile(z) as f:self.assertEqual(set(f.namelist()),{"summary.json","main_baseline/report.json"})
    @patch("full_validation.ds.require_closed")
    def test_recovery_receipt_bound_to_original_profile(self,closed):
        import json
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            first=root/"first";first.mkdir();second=root/"second";second.mkdir()
            p=first/"GamerProfile.xml";p.write_bytes(PROFILE)
            other=second/"GamerProfile.xml";other.write_bytes(PROFILE)
            out=root/"campaign";out.mkdir()
            backup=out/"original.GamerProfile.xml";backup.write_bytes(PROFILE)
            receipt={"profile":str(p.resolve()),"backup":backup.name,"sha256":v.digest(PROFILE)}
            (out/"recovery.json").write_text(json.dumps(receipt),encoding="utf-8")
            self.assertEqual(v.recovery_inputs(out),(p.resolve(),backup,v.digest(PROFILE)))
            self.assertEqual(v.recovery_inputs(out,p),(p.resolve(),backup,v.digest(PROFILE)))
            with self.assertRaisesRegex(ValueError,"differs"):v.recovery_inputs(out,other)
            for bad in ({"backup":"../original.GamerProfile.xml"},{"sha256":"x"*64},{"profile":"GamerProfile.xml"}):
                (out/"recovery.json").write_text(json.dumps(dict(receipt,**bad)),encoding="utf-8")
                with self.assertRaises(ValueError):v.recovery_inputs(out)
            (out/"recovery.json").write_text(json.dumps(receipt),encoding="utf-8")
            backup.write_bytes(b"changed")
            with self.assertRaisesRegex(ValueError,"backup hash"):v.recovery_inputs(out)
            self.assertEqual(other.read_bytes(),PROFILE)
    @patch("full_validation.ds.require_closed")
    def test_recovery_refuses_changed_profile_and_noop(self,closed):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);p=root/"GamerProfile.xml";backup=root/"backup.xml"
            p.write_bytes(PROFILE);backup.write_bytes(PROFILE)
            with patch("full_validation.replace_profile") as replace:
                v.recover_profile(p,backup,v.digest(PROFILE),expected_current=PROFILE)
                replace.assert_not_called()
            changed=PROFILE.replace(b'AntiAliasingMode="6"',b'AntiAliasingMode="0"')
            self.assertNotEqual(changed,PROFILE)
            p.write_bytes(changed)
            with self.assertRaisesRegex(ValueError,"since recovery approval"):
                v.recover_profile(p,backup,v.digest(PROFILE),expected_current=PROFILE)
            self.assertEqual(p.read_bytes(),changed)
            v.recover_profile(p,backup,v.digest(PROFILE),expected_current=changed)
            self.assertEqual(p.read_bytes(),PROFILE)
    @patch("full_validation.ds.require_closed")
    @patch("full_validation.ds.install")
    @patch("full_validation.ds.uninstall",return_value={"retained":[]})
    @patch("full_validation.run_phase",side_effect=ValueError("simulated"))
    def test_restores_after_failure(self,run,uninstall,install,closed):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);p=root/"GamerProfile.xml";p.write_bytes(PROFILE)
            out=root/"out";dest=v.campaign(root,p,out,10,ask=lambda _:"y")
            self.assertEqual(p.read_bytes(),PROFILE)
            self.assertTrue(dest.is_file())
            uninstall.assert_called_once_with(root)
    @patch("full_validation.ds.require_closed")
    @patch("full_validation.ds.install",side_effect=ValueError("conflicting DLL"))
    @patch("full_validation.ds.uninstall")
    def test_install_conflict_no_cleanup(self,uninstall,install,closed):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);p=root/"GamerProfile.xml";p.write_bytes(PROFILE)
            v.campaign(root,p,root/"out",10,ask=lambda _:"y")
            self.assertEqual(p.read_bytes(),PROFILE)
            uninstall.assert_not_called()
if __name__=="__main__":unittest.main()
