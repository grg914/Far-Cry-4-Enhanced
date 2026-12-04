import unittest
from stage import parse,transform_profile,defaults,SCHEMA
class ProfileRatioTests(unittest.TestCase):
    def test_preserve_and_combined_edits(self):
        cases=((1600,1200,800,600),(1920,1080,1280,720),(2560,1600,1280,800),
               (3440,1440,1720,720),(5120,1440,2560,720),(3440,1440,1280,720))
        for w,h,qw,qh in cases:
            for wide in ('0','1'):
                raw=(f'<GamerProfile><RenderProfile ResolutionX="{w}" ResolutionY="{h}" AspectRatio="0" '
                     f'UseWidescreenFOV="{wide}" FOVScaleFactor="1.50" DisableLoadingMip0="1" AlphaToCoverage="2" '
                     f'AntiAliasingMode="5"><CustomQuality><quality ResolutionX="{qw}" ResolutionY="{qh}"/>'
                     '</CustomQuality></RenderProfile></GamerProfile>').encode('ascii')
                with self.subTest(extent=(w,h,qw,qh),wide=wide):
                    self.assertEqual(transform_profile(defaults(),raw)[0],raw)
                    for mip,mip_value in (('full','0'),('reduced','1')):
                        for a in ('0','1','2'):
                            s=parse(f'fov_mode=custom\nfov_scale_pct=175\nmip0={mip}\nalpha_to_coverage={a}')
                            actual,report=transform_profile(s,raw)
                            expected=raw.replace(b'FOVScaleFactor="1.50"',b'FOVScaleFactor="1.75"').replace(b'DisableLoadingMip0="1"',f'DisableLoadingMip0="{mip_value}"'.encode()).replace(b'AlphaToCoverage="2"',f'AlphaToCoverage="{a}"'.encode())
                            self.assertEqual(actual,expected)
                            geo=report['profile_geometry']
                            self.assertEqual(geo['widescreen_fov_raw'],wide)
                            self.assertEqual(geo['same_aspect_if_both_present'],w*qh==h*qw)
                            self.assertFalse(geo['actual_render_resolution_verified'])
                            self.assertEqual(transform_profile(s,actual)[0],actual)
                    for mode in ('quality_k','quality_m','balanced_k','performance_m','dlaa_k'):
                        for a in ('1','2'):
                            with self.assertRaises(ValueError):parse(f'upscaler={mode}\nalpha_to_coverage={a}')
    def test_hdr_ranges_guarantee_white_limits(self):
        self.assertLessEqual(SCHEMA['paper_white']['max'],SCHEMA['peak_nits']['min'])
        self.assertLessEqual(SCHEMA['ui_white']['max'],SCHEMA['peak_nits']['min'])
if __name__=='__main__':unittest.main()
