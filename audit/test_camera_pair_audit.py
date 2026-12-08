import struct
import unittest

from private_ngx_trial import _CAMERA_PAIR_GROUPS,_WATER_VS,_WATER_PS
from camera_pair_audit import analyze,fit_column


def fixture(scale=1.,dx=0.,dy=0.,zw=False,nonfinite=False,extent=False):
    groups={k:[0.]*n for k,n in _CAMERA_PAIR_GROUPS.items()}
    groups[176]=[2.,0.,0.,0.,0.,3.,0.,0.,0.,0.,.1,1.,0.,0.,1.,0.]
    groups[120]=groups[176][:]
    groups[208]=[1920.,1080.,1/1920.,1/1080.,0.,0.]
    cand={k:v[:] for k,v in groups.items()}
    a=groups[176]
    cand[176][:4]=[scale*x+dx*y for x,y in zip(a[:4],a[12:])]
    cand[176][4:8]=[x+dy*y for x,y in zip(a[4:8],a[12:])]
    cand[120][0]*=scale
    cand[32][0]=-0.
    if zw:cand[176][8]=1.
    if nonfinite:cand[88][0]=float("nan")
    if extent:cand[208][0]=1280.
    labels=["pair interval=2 reference_ordinal=5 candidate_ordinal=9 upload=7 width=1920 height=1080",
            "reference_vs_"+"a"*64+"_ps_"+"b"*64,
            f"candidate_vs_{_WATER_VS}_ps_{_WATER_PS}"]
    for side,values in (("reference",groups),("candidate",cand)):
        for k,words in values.items():
            labels.append(f"{side}_{k}"+"".join("_"+struct.pack(">f",x).hex() for x in words))
    return {"schema":1,"source_commit":"a"*40,"logs":{"trial.ngx-camera-pair.log":[
        s+" pid=1 tid=2 value=0x00000000" for s in labels]}}


class CameraPairAuditTests(unittest.TestCase):
    def test_shift_and_scale(self):
        r=analyze(fixture(scale=1.25,dx=.00025,dy=-.0005))
        self.assertEqual(r["status"],"compared")
        self.assertTrue(r["combined"]["zw_numerically_equal"])
        self.assertAlmostEqual(r["combined"]["x"]["scale_fit"],1.25)
        self.assertAlmostEqual(r["combined"]["x"]["pixel_shift_fit"],.24)
        self.assertAlmostEqual(r["combined"]["y"]["pixel_shift_fit"],.27)
        self.assertAlmostEqual(r["combined"]["x"]["max_coefficient_residual"],0.)
        self.assertGreater(r["combined"]["x"]["pure_shift_max_coefficient_residual"],0.)
        self.assertEqual(r["standalone_focal_ratio"]["x"],1.25)
        self.assertEqual(r["groups"]["32"]["bit_different_word_indices"],[32])
        self.assertEqual(r["groups"]["32"]["numeric_different_word_indices"],[])
        self.assertFalse(r["activation_allowed"])
        self.assertFalse(r["raster_equivalence_verified"])

    def test_depth_or_invalid_data(self):
        self.assertFalse(analyze(fixture(zw=True))["combined"]["zw_numerically_equal"])
        self.assertEqual(analyze(fixture(nonfinite=True))["status"],"nonfinite_words")
        self.assertEqual(analyze(fixture(extent=True))["status"],"viewport_extent_mismatch")
        r=fixture();r["logs"]["trial.ngx-camera-pair.log"].pop()
        self.assertEqual(analyze(r)["status"],"incomplete_or_invalid")
        r["logs"]={}
        self.assertEqual(analyze(r)["status"],"unavailable")
        self.assertIsNone(fit_column([0.,0.,1.,0.],[0.,0.,2.,0.],[0.,0.,3.,0.],1920,1))


if __name__=="__main__":
    unittest.main()
