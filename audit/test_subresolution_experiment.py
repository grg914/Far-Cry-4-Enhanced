import copy
import tempfile
import unittest
from pathlib import Path
from subresolution_experiment import variants,parse_profile,compare,stage
from test_runtime_report import report,desc,SHA

PROFILE=b'<GamerProfile><RenderProfile Quality="custom" ResolutionX="3840" ResolutionY="2160" FOVScaleFactor="1.5" AntiAliasingMode="6"><CustomQuality><quality id="custom" ResolutionX="1280" ResolutionY="720" TextureQuality="ultrahigh"/></CustomQuality></RenderProfile></GamerProfile>'
class ExperimentTests(unittest.TestCase):
    def test_independent_variants(self):
        v,m=variants(PROFILE,2560,1440)
        self.assertEqual(v["baseline"],PROFILE)
        _,r,q=parse_profile(v["quality_fields"])
        self.assertEqual(q.get("ResolutionX"),"2560")
        self.assertIsNone(r.get("EnableSubResolution"))
        _,r,q=parse_profile(v["experimental_root_fields"])
        self.assertEqual(q.get("ResolutionX"),"1280")
        self.assertEqual(r.get("SubResolutionX"),"2560")
        for data in v.values():
            _,r,q=parse_profile(data)
            self.assertEqual(r.get("ResolutionX"),"3840")
            self.assertEqual(r.get("FOVScaleFactor"),"1.5")
            self.assertEqual(r.get("AntiAliasingMode"),"6")
            self.assertEqual(q.get("TextureQuality"),"ultrahigh")
        self.assertFalse(m["activation_allowed"])
    def test_no_overwrite(self):
        with tempfile.TemporaryDirectory() as t:
            p=Path(t)/"GamerProfile.xml";p.write_bytes(PROFILE)
            out=Path(t)/"experiment"
            stage(p,out,2560,1440)
            with self.assertRaises(FileExistsError):stage(p,out,2560,1440)
            self.assertEqual(p.read_bytes(),PROFILE)
    def test_invalid_geometry(self):
        for wh in ((1280,720),(2560,1400),(3840,2160)):
            with self.assertRaises(ValueError):variants(PROFILE,*wh)
    def test_report_comparison(self):
        a=report();a["frames"][0]["draw"]=dict(kind=1,elements=3,instances=1)
        b=copy.deepcopy(a);b["frames"][0]["inputs"]=[desc(96,54) for _ in range(5)]
        # Request >=64 on both axes, so use an exactly scaled larger fixture.
        for x in (a,b):
            x["frames"][0]["backbuffer"]=desc(384,216)
        a["frames"][0]["inputs"]=[desc(256,144) for _ in range(5)]
        b["frames"][0]["inputs"]=[desc(192,108) for _ in range(5)]
        result=compare(a,b,{SHA},(192,108))
        self.assertEqual(result["matching_extent_candidates"],1)
        self.assertFalse(result["engine_control_verified"])
        self.assertFalse(result["activation_allowed"])
        b["frames"][0]["backbuffer"]=desc(192,108)
        self.assertEqual(compare(a,b,{SHA},(192,108))["matched_shaders"][0]["status"],"display_changed")
        b["frames"][0]["backbuffer"]=desc(384,216)
        b["frames"].append(copy.deepcopy(b["frames"][0]))
        b["frames"][1]["inputs"][0]=desc(128,72)
        b["frames"][1]["inputs"][2]=desc(128,72)
        self.assertEqual(compare(a,b,{SHA},(192,108))["matched_shaders"][0]["status"],"ambiguous_geometry")
if __name__=="__main__":unittest.main()
