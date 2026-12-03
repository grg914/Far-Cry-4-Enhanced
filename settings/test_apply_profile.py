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
            self.assertTrue(a.restore(p,r,ask=lambda _:"y"));self.assertEqual(p.read_bytes(),PROFILE)
            self.assertFalse(a.restore(p,r,ask=lambda _:"y"))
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
