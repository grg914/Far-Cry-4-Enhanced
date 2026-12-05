import copy
import struct
import unittest
from analyze_runtime_report import final_blit_state,producer_raster_state,publication_draw,pre_tonemap_resolve_leads,FRAME_ROUTE_SHADERS,publication_resolve_leads,shader_resolve_candidates,publication_binding_paths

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
    def test_native_msaa_blit(self):
        e=fixture();e["sha256"]="e1be180844d58da6459ac83ba031cbe6284c28eba1a70145b8eff58d9509c5e2"
        self.assertFalse(final_blit_state(e)["raster_coverage_verified"])
        self.assertFalse(final_blit_state(e)["activation_allowed"])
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
class ProducerRasterTests(unittest.TestCase):
    def test_producer_state_and_scope(self):
        e=fixture()
        e["sha256"]=FRAME_ROUTE_SHADERS["compose"]
        e["backbuffer_rtv_mask"]=0
        e["outputs"]=[[0,5,3840,2160,1,87],[1,6,3840,2160,1,61]]
        state=e.pop("final_blit_state")
        state.update(hull_shader_bound=False,domain_shader_bound=False,depth_bound=True)
        e["producer_raster_state"]=state
        r=producer_raster_state(e)
        self.assertEqual(r["viewports"][1],[0,0,3840,2160,0,1])
        self.assertTrue(r["depth_bound"])
        self.assertFalse(r["viewport_selection_verified"])
        self.assertFalse(r["activation_allowed"])
        self.assertIsNone(final_blit_state(e))
        for bad in ({"outputs":[]},{"sha256":"a"*64},{"backbuffer_rtv_mask":1},{"stage":"compute"}):
            with self.assertRaises(ValueError):producer_raster_state({**e,**bad})
        with self.assertRaises(ValueError):producer_raster_state({**e,"producer_raster_state":{**state,"depth_bound":1}})
        del e["producer_raster_state"];self.assertIsNone(producer_raster_state(e))

    def test_output_policy(self):
        e=fixture();e.update(sha256=FRAME_ROUTE_SHADERS["compose"],backbuffer_rtv_mask=0,
            outputs=[[0,5,3840,2160,2,87],[1,6,3840,2160,2,61]])
        state=e.pop("final_blit_state")
        state.update(hull_shader_bound=False,domain_shader_bound=False,depth_bound=False,scissor_enabled=False)
        e["producer_raster_state"]=state
        self.assertNotIn("output_policy",producer_raster_state(e))
        state["output_policy"]=[3,0,1,0,0,15,1,3,0]
        result=producer_raster_state(e)["output_policy"]
        self.assertTrue(result["native_mrt_full_write_candidate"])
        self.assertFalse(result["actual_coverage_verified"])
        for i,value in ((0,1),(1,1),(3,1),(4,2),(5,7),(6,0),(7,2),(8,1)):
            q=state["output_policy"];old=q[i];q[i]=value
            self.assertFalse(producer_raster_state(e)["output_policy"]["native_mrt_full_write_candidate"])
            q[i]=old
        for i,value in ((0,True),(1,2),(3,4),(5,16),(7,0)):
            q=state["output_policy"];old=q[i];q[i]=value
            with self.assertRaises(ValueError):producer_raster_state(e)
            q[i]=old

class PublicationDrawTests(unittest.TestCase):
    def test_signature_and_draw_are_optional(self):
        e=fixture();r=e["final_blit_state"]
        self.assertIsNone(final_blit_state(e)["vertex_viewport_index_output"])
        self.assertIsNone(publication_draw(e))
        r.update(vertex_sha256="ab"*32,vertex_viewport_index_output=False,
                 hull_shader_bound=False,domain_shader_bound=False,depth_bound=False,geometry_shader_bound=False)
        self.assertTrue(final_blit_state(e)["viewport0_default_candidate"])
        self.assertFalse(final_blit_state(e)["viewport_selection_verified"])
        for key in ("hull_shader_bound","domain_shader_bound","geometry_shader_bound","vertex_viewport_index_output"):
            r[key]=True
            self.assertFalse(final_blit_state(e)["viewport0_default_candidate"])
            r[key]=False
        r["vertex_sha256"]=None
        with self.assertRaises(ValueError):final_blit_state(e)
        r["vertex_viewport_index_output"]=None
        self.assertFalse(final_blit_state(e)["viewport0_default_candidate"])
        e["draw"]=[2,6,1,5,-2,0]
        self.assertEqual(publication_draw(e)["base_vertex"],-2)
        for bad in ([0,3,1,0,0,0],[1,0,1,0,0,0],[1,3,2,0,0,0],[1,3,1,0,-1,0],[3,3,1,0,0,-1],[4,3,1,0,0,True]):
            with self.assertRaises(ValueError):publication_draw({**e,"draw":bad})
        with self.assertRaises(ValueError):publication_draw({**e,"stage":"compute"})

class ResolveTests(unittest.TestCase):
    def test_resolve_provenance(self):
        sha="130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5"
        src=[3840,2160,2,87];dst=[3840,2160,1,87]
        event={"segment":1,"ordinal":100,"stage":"pixel","sha256":sha,"outputs":[[0,5,*src]]}
        row={"segment":1,"source_id":5,"producer_ordinal":100,"ordinal":101,"source":src,"destination":dst,"format":87,"destination_backbuffer":True}
        self.assertIsNone(publication_resolve_leads({},[event]))
        self.assertEqual(publication_resolve_leads({"resolve_leads":[]},[event]),[])
        valid=publication_resolve_leads({"resolve_leads":[row]},[event])[0]
        self.assertFalse(valid["gpu_completion_verified"])
        self.assertTrue(valid["destination_backbuffer"])
        for field,value in (("segment",2),("source_id",6),("ordinal",100),("destination",[2560,1440,1,87]),("source",[3840,2160,1,87]),("format",10),("destination_backbuffer",1)):
            with self.subTest(field=field),self.assertRaises(ValueError):
                publication_resolve_leads({"resolve_leads":[{**row,field:value}]},[event])
        with self.assertRaises(ValueError):publication_resolve_leads({"resolve_leads":[row,row]},[event])
        with self.assertRaises(ValueError):publication_resolve_leads({"resolve_leads":[{**row,"ordinal":103}]},[event,{**event,"ordinal":102}])
class ShaderResolveTests(unittest.TestCase):
    def test_identity_not_descriptor(self):
        p={"segment":1,"ordinal":10,"stage":"pixel","sha256":FRAME_ROUTE_SHADERS["compose"],"inputs":[],"outputs":[[0,5,3840,2160,2,87]]}
        c={"segment":1,"ordinal":11,"stage":"pixel","sha256":"d44dfe8af1bf1a227a1a28ed1a22f52b1c06e84e8eb815df2770999ea66c0874","inputs":[[1,5,3840,2160,2,87]],"outputs":[],"backbuffer_rtv_mask":1}
        row=shader_resolve_candidates([p,c])[0]
        self.assertEqual(row["producer_ordinal"],10)
        self.assertFalse(row["activation_allowed"])
        self.assertIsNone(shader_resolve_candidates([p,{**c,"segment":2}])[0]["producer_ordinal"])
        self.assertIsNone(shader_resolve_candidates([p,{**c,"inputs":[[1,6,3840,2160,2,87]]}])[0]["producer_ordinal"])
        other={**p,"ordinal":11,"sha256":"a"*64}
        self.assertIsNone(shader_resolve_candidates([p,other,{**c,"ordinal":12}])[0]["producer_ordinal"])
class PreTonemapResolveTests(unittest.TestCase):
    def test_exact_resolve_and_observed_writer(self):
        src=[0,6,3840,2160,2,10];dst=[0,7,3840,2160,1,10]
        resolve={"segment":1,"ordinal":10,"stage":"pixel","sha256":"e1be180844d58da6459ac83ba031cbe6284c28eba1a70145b8eff58d9509c5e2","inputs":[src],"outputs":[dst],"backbuffer_rtv_mask":0}
        compose={"segment":1,"ordinal":81,"stage":"pixel","sha256":FRAME_ROUTE_SHADERS["compose"],"inputs":[dst],"outputs":[]}
        result=pre_tonemap_resolve_leads([resolve,compose])
        self.assertEqual(len(result),1)
        self.assertEqual(result[0]["resolve_ordinal"],10)
        self.assertFalse(result[0]["activation_allowed"])
        self.assertFalse(result[0]["primary_scene_samples_verified"])
        for changed in ({"segment":2},{"inputs":[[0,8,*dst[2:]]]},{"inputs":[[1,*dst[1:]]]}):
            self.assertEqual(pre_tonemap_resolve_leads([resolve,{**compose,**changed}]),[])
        for changed in ({"sha256":"a"*64},{"inputs":[[0,6,1920,1080,2,10]]},
                        {"inputs":[[0,6,3840,2160,1,10]]},{"inputs":[[0,6,3840,2160,2,87]]},
                        {"backbuffer_rtv_mask":1},{"outputs":[dst,[1,8,*dst[2:]]]}):
            self.assertEqual(pre_tonemap_resolve_leads([{**resolve,**changed},compose]),[])
        overwrite={**resolve,"ordinal":80,"sha256":"a"*64,"inputs":[]}
        self.assertEqual(pre_tonemap_resolve_leads([resolve,overwrite,compose]),[])

class PublicationPathsTests(unittest.TestCase):
    def test_path_and_overwrite(self):
        src=[0,5,3840,2160,2,87];dst=[0,6,3840,2160,1,28]
        p={"segment":1,"ordinal":10,"stage":"pixel","sha256":FRAME_ROUTE_SHADERS["compose"],"inputs":[],"outputs":[src]}
        c={"segment":1,"ordinal":11,"stage":"pixel","sha256":"a"*64,"inputs":[[7,*src[1:]]],"outputs":[dst]}
        b={"segment":1,"ordinal":12,"stage":"pixel","sha256":"b"*64,"inputs":[dst],"outputs":[],"backbuffer_rtv_mask":1}
        x=publication_binding_paths([p,c,b])
        self.assertTrue(x["backbuffer"][0]["producer_connected"])
        self.assertEqual([n["ordinal"] for n in x["backbuffer"][0]["paths"][0]["path"]],[10,11])
        self.assertFalse(x["activation_allowed"])
        self.assertFalse(publication_binding_paths([p,c,{**b,"segment":2}])["backbuffer"][0]["producer_connected"])
        self.assertFalse(publication_binding_paths([p,c,{**b,"inputs":[[0,6,3840,2160,1,87]]}])["backbuffer"][0]["producer_connected"])
        overwrite={**c,"ordinal":12,"stage":"compute","inputs":[]}
        self.assertFalse(publication_binding_paths([p,c,overwrite,{**b,"ordinal":13}])["backbuffer"][0]["producer_connected"])
        self.assertFalse(publication_binding_paths([p,{**b,"inputs":[[0,7,*src[2:]]]}])["backbuffer"][0]["producer_connected"])
if __name__=="__main__":unittest.main()
