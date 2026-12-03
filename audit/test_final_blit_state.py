import copy
import struct
import unittest
from analyze_runtime_report import final_blit_state,FRAME_ROUTE_SHADERS

def fixture():
    def words(*v):return list(struct.unpack("<6I",struct.pack("<6f",*v)))
    return {"stage":"pixel","sha256":FRAME_ROUTE_SHADERS["copy"],"backbuffer_rtv_mask":1,"viewport_count":2,
            "final_blit_state":{"viewport_words":[words(0,0,2560,1440,0,1),words(0,0,3840,2160,0,1)],
                                "scissors":[[0,0,3840,2160]],"scissor_enabled":True,"sampler0":[21,3,3,3],
                                "topology":5,"geometry_shader_bound":True}}

class FinalBlitTests(unittest.TestCase):
    def test_old_and_new(self):
        e=fixture();r=final_blit_state(e)
        self.assertEqual(r["viewports"][1],[0,0,3840,2160,0,1])
        self.assertFalse(r["uv_verified"]);self.assertFalse(r["viewport_selection_verified"])
        self.assertFalse(r["activation_allowed"])
        del e["final_blit_state"];self.assertIsNone(final_blit_state(e))
    def test_vertex_identity_optional(self):
        e=fixture()
        self.assertIsNone(final_blit_state(e)["vertex_sha256"])
        for value in (None,"ab"*32):
            e["final_blit_state"]["vertex_sha256"]=value
            self.assertEqual(final_blit_state(e)["vertex_sha256"],value)
        for value in ("abc","G"*64,12):
            e["final_blit_state"]["vertex_sha256"]=value
            with self.assertRaisesRegex(ValueError,"vertex digest"):final_blit_state(e)
    def test_bad_provenance_and_values(self):
        for field,value in (("backbuffer_rtv_mask",0),("sha256","a"*64),("viewport_count",3),("stage","compute")):
            e=fixture();e[field]=value
            with self.assertRaises(ValueError):final_blit_state(e)
        for field,value in (("viewport_words",[[0]*6,[0x7fc00000]*6]),("scissors",[[0,0,0,2**31]]),("sampler0",[21,0,3,3]),("geometry_shader_bound",1)):
            e=fixture();e["final_blit_state"][field]=value
            with self.assertRaises(ValueError):final_blit_state(e)
if __name__=="__main__":unittest.main()
