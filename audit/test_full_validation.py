import tempfile,unittest,zipfile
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
