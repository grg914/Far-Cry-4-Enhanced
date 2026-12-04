import tempfile,unittest
from pathlib import Path
from unittest.mock import patch
from stage import parse
import apply_profile as a
PROFILE=b'<GamerProfile><RenderProfile FOVScaleFactor="1.5" AntiAliasingMode="5"><CustomQuality><quality LightingQuality="high" TextureQuality="high"/></CustomQuality></RenderProfile></GamerProfile>'
class ApplyTests(unittest.TestCase):
    @patch("apply_profile.require_closed")
    @patch("full_validation.ds.require_closed")
    def test_apply_restore(self,closed,closed2):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"GamerProfile.xml";p.write_bytes(PROFILE);r=Path(tmp)/"backup"
            result=a.apply(p,parse("fov_mode=custom\nfov_scale_pct=175\nlighting_quality=ultrahigh"),r,ask=lambda _:"y")
            self.assertIn(b'FOVScaleFactor="1.75"',p.read_bytes());self.assertIn(b'LightingQuality="ultrahigh"',p.read_bytes())
            self.assertIn(b'AntiAliasingMode="5"',p.read_bytes());self.assertFalse(result["quality_staging"]["engine_application_verified"])
            self.assertEqual(p.read_bytes(),PROFILE.replace(b'FOVScaleFactor="1.5"',b'FOVScaleFactor="1.75"').replace(b'AntiAliasingMode="5">',b'AntiAliasingMode="5" Quality="custom">').replace(b'LightingQuality="high"',b'LightingQuality="ultrahigh"'))
            self.assertTrue(a.restore(p,r,ask=lambda _:"y"));self.assertEqual(p.read_bytes(),PROFILE)
            self.assertFalse(a.restore(p,r,ask=lambda _:"y"))
    @patch("apply_profile.require_closed")
    @patch("full_validation.ds.require_closed")
    def test_performance_apply_restore(self,closed,closed2):
        raw=PROFILE.replace(b'AntiAliasingMode="5"',b'AntiAliasingMode="5" GPUMaxBufferedFrames="0" DisableLoadingMip0="0" UseMotionBlur="1" TreeTessellationLevel="1"')
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"GamerProfile.xml";p.write_bytes(raw);r=Path(tmp)/"backup"
            a.apply(p,parse("gpu_buffered_frames=1\nmip0=reduced\nmotion_blur=off\ntree_tessellation=off"),r,ask=lambda _:"y")
            for field in (b'GPUMaxBufferedFrames="1"',b'DisableLoadingMip0="1"',b'UseMotionBlur="0"',b'TreeTessellationLevel="0"',b'AntiAliasingMode="5"'):
                self.assertIn(field,p.read_bytes())
            self.assertTrue(a.restore(p,r,ask=lambda _:"y"))
            self.assertEqual(p.read_bytes(),raw)
    def test_inactive_preferences_do_not_apply(self):
        request=parse("fov_scale_pct=175\nads_scale_pct=70\npeak_nits=1500\nsharpness_pct=30")
        raw,report=a.prepare(request,PROFILE)
        self.assertEqual(raw,PROFILE)
        self.assertEqual(set(report["inactive_preferences_not_applied"]),{"fov_scale_pct","ads_scale_pct","peak_nits","sharpness_pct"})
        for parent in ("ads_mode=custom","hdr=scrgb","natural=on"):
            with self.assertRaises(ValueError):a.prepare(parse(parent),PROFILE)
        active,report=a.prepare(parse("fov_mode=custom\nfov_scale_pct=175\npeak_nits=1500"),PROFILE)
        self.assertIn(b'FOVScaleFactor="1.75"',active)
        self.assertEqual(report["inactive_preferences_not_applied"],["peak_nits"])
    def test_pending_and_missing_fields(self):
        for request in ("upscaler=dlaa_k","ads_mode=custom","reflex=on","fps_overlay=on","mip0=full"):
            with self.subTest(request=request),self.assertRaises(ValueError):a.prepare(parse(request),PROFILE)
    @patch("apply_profile.require_closed")
    @patch("full_validation.ds.require_closed")
    def test_no_clobber(self,closed,closed2):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"GamerProfile.xml";p.write_bytes(PROFILE);r=Path(tmp)/"backup"
            a.apply(p,parse("lighting_quality=ultrahigh"),r,ask=lambda _:"y")
            p.write_bytes(b"<newer/>")
            with self.assertRaises(ValueError):a.restore(p,r,ask=lambda _:"y")
            self.assertEqual(p.read_bytes(),b"<newer/>")
    @patch("apply_profile.require_closed")
    def test_preserve_is_byte_exact_noop(self,closed):
        raw=b'<?xml version="1.0"?>\n\n'+PROFILE+b'\n'
        transformed,report=a.prepare(parse(""),raw)
        self.assertEqual(transformed,raw)
        self.assertFalse(report["profile_bytes_changed"])
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"GamerProfile.xml";p.write_bytes(raw);r=Path(tmp)/"backup"
            self.assertIsNone(a.apply(p,parse(""),r,ask=lambda _:self.fail("no-op prompted")))
            self.assertFalse(r.exists())
            self.assertEqual(p.read_bytes(),raw)
    @patch("apply_profile.require_closed")
    @patch("full_validation.ds.require_closed")
    def test_late_profile_change_preserved(self,closed,closed2):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"GamerProfile.xml";p.write_bytes(PROFILE);r=Path(tmp)/"backup"
            newer=PROFILE.replace(b'AntiAliasingMode="5"',b'AntiAliasingMode="6"')
            # A change after receipt and temp-file preparation, before replace.
            import full_validation as v
            original_fsync=v.os.fsync
            original_replace=v.replace_profile
            def change(fd):
                original_fsync(fd)
                p.write_bytes(newer)
            def replace(*args,**kwargs):
                with patch("full_validation.os.fsync",side_effect=change):
                    return original_replace(*args,**kwargs)
            with patch("apply_profile.replace_profile",side_effect=replace):
                with self.assertRaisesRegex(ValueError,"profile changed before replacement"):
                    a.apply(p,parse("lighting_quality=ultrahigh"),r,ask=lambda _:"y")
            self.assertEqual(p.read_bytes(),newer)
            self.assertEqual((r/"original.GamerProfile.xml").read_bytes(),PROFILE)
            self.assertEqual(list(p.parent.glob(".fc4-validation-*.tmp")),[])
    @patch("apply_profile.require_closed")
    @patch("full_validation.ds.require_closed")
    def test_late_restore_change_preserved(self,closed,closed2):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"GamerProfile.xml";p.write_bytes(PROFILE);r=Path(tmp)/"backup"
            a.apply(p,parse("lighting_quality=ultrahigh"),r,ask=lambda _:"y")
            newer=p.read_bytes().replace(b'AntiAliasingMode="5"',b'AntiAliasingMode="6"')
            import full_validation as v
            original_fsync=v.os.fsync
            def change(fd):
                original_fsync(fd)
                p.write_bytes(newer)
            with patch("full_validation.os.fsync",side_effect=change):
                with self.assertRaisesRegex(ValueError,"profile changed before replacement"):
                    a.restore(p,r,ask=lambda _:"y")
            self.assertEqual(p.read_bytes(),newer)
            self.assertEqual((r/"original.GamerProfile.xml").read_bytes(),PROFILE)
    def test_unsupported_xml_still_rejected(self):
        for raw in (b'<!DOCTYPE GamerProfile>'+PROFILE,b'<!--comment-->'+PROFILE):
            with self.assertRaises(ValueError):
                a.prepare(parse(""),raw)
    def test_already_effective_preserves_original_bytes(self):
        raw=PROFILE.replace(b'LightingQuality="high"',b'LightingQuality="ultrahigh"').replace(b'<RenderProfile ',b'<RenderProfile Quality="custom" ')+b'\n'
        transformed,report=a.prepare(parse("lighting_quality=ultrahigh"),raw)
        self.assertEqual(transformed,raw)
        self.assertFalse(report["profile_bytes_changed"])
if __name__=="__main__":unittest.main()
