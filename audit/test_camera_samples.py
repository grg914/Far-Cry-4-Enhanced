import tempfile
import unittest
from pathlib import Path
import struct
from analyze_camera_samples import COLUMNS,EXTENDED_COLUMNS,IDENTITY_COLUMNS,analyze_camera_inventory

def row(ordinal=10,interval=1,shift=0.,state=3,storage=2):
    # Synthetic row-vector projection, near=1 far=100, viewport=160x90.
    matrix=[1.125,0,0,0,0,2,0,0,shift,0,100/99,1,0,0,-100/99,0]
    if storage==3:matrix=[matrix[j*4+i] for i in range(4) for j in range(4)]
    words="".join(f"{struct.unpack('<I',struct.pack('<f',x))[0]:08x}" for x in matrix) if state==3 else ""
    return ",".join(map(str,["a"*64,ordinal,interval,3,16,storage,80,0,5,state,0,0,160,90,0,1,words]))
class CameraSamplesTests(unittest.TestCase):
    def test_candidates_and_relative_jitter(self):
        with tempfile.TemporaryDirectory() as t:
            p=Path(t)/"report.camera.csv"
            p.write_text(",".join(COLUMNS)+"\n"+row()+"\n"+row(20,2,.00625)+"\n")
            result=analyze_camera_inventory(p,{"frames":[{"presentation_interval":1,"command_ordinal":11}]})
            self.assertEqual(result["samples"][0]["nearby_temporal_observations"],[0])
            self.assertAlmostEqual(result["samples"][0]["projection_candidates"][0]["near_candidate"],1)
            self.assertAlmostEqual(result["relative_jitter_leads"][0]["relative_offset_pixels"][0],.5)
            self.assertFalse(result["activation_allowed"])
    def test_column_storage_and_pending(self):
        with tempfile.TemporaryDirectory() as t:
            p=Path(t)/"report.camera.csv"
            p.write_text(",".join(COLUMNS)+"\n"+row(storage=3)+"\n"+row(20,2,state=2,storage=3)+"\n")
            result=analyze_camera_inventory(p,{"frames":[]})
            self.assertEqual(result["samples"][0]["projection_candidates"][0]["orientation"],"row_vector")
            self.assertEqual(result["samples"][1]["projection_candidates"],[])
    def test_reject_duplicate_and_bad_words(self):
        with tempfile.TemporaryDirectory() as t:
            p=Path(t)/"report.camera.csv"
            for lines in (row()+"\n"+row(20),row()[:-1],row(20,2)+"\n"+row(10,1)):
                p.write_text(",".join(COLUMNS)+"\n"+lines+"\n")
                with self.assertRaises(ValueError):analyze_camera_inventory(p,{"frames":[]})
    def test_optional_matrix_inverse_and_continuity(self):
        def hexwords(values):
            return "".join(f"{struct.unpack('<I',struct.pack('<f',x))[0]:08x}" for x in values)
        identity=[float(i%5==0) for i in range(16)]
        inverse=[1/1.125,0,0,0,0,.5,0,0,0,0,0,-.99,0,0,1,1]
        def extended(ordinal,interval):
            fields=row(ordinal,interval).split(",");fields[6]="272";fields[8]="17"
            return ",".join(fields+["80","2",hexwords(inverse),"144","2",hexwords(identity),"208","2",hexwords(identity)])
        with tempfile.TemporaryDirectory() as t:
            p=Path(t)/"report.camera.csv"
            p.write_text(",".join(EXTENDED_COLUMNS)+"\n"+extended(10,1)+"\n"+extended(20,2)+"\n")
            result=analyze_camera_inventory(p,{"frames":[]})
            self.assertTrue(result["samples"][0]["inverse_consistent_candidate"])
            self.assertTrue(result["view_rotation_continuity_leads"][0]["consistent_candidate"])
            self.assertFalse(result["activation_allowed"])
            p.write_text(",".join(EXTENDED_COLUMNS)+"\n"+extended(10,1).replace(",80,2,",",16,2,")+"\n")
            with self.assertRaises(ValueError):analyze_camera_inventory(p,{"frames":[]})
    def test_scene_geometry_links(self):
        with tempfile.TemporaryDirectory() as t:
            p=Path(t)/"report.camera.csv"
            p.write_text(",".join(COLUMNS)+"\n"+row()+"\n"+row(20,2)+"\n")
            frame={"presentation_interval":1,"command_ordinal":12,"match":1,
                   "scene":[160,90],"motion_scene_geometry":"smaller_candidate",
                   "draw":{"nonempty_submission":True}}
            frames=[frame,dict(frame,command_ordinal=13,scene=[160,160]),
                    dict(frame,command_ordinal=14,motion_scene_geometry="multisampled"),
                    dict(frame,command_ordinal=15,match=2),
                    dict(frame,command_ordinal=16,draw={"nonempty_submission":False}),
                    dict(frame,command_ordinal=9),dict(frame,presentation_interval=3)]
            result=analyze_camera_inventory(p,{"frames":frames})
            self.assertEqual(len(result["scene_geometry_links"]),1)
            link=result["scene_geometry_links"][0]
            self.assertEqual((link["camera_index"],link["observation_index"],link["command_distance"]),(0,0,2))
            self.assertFalse(link["same_camera_verified"])
            self.assertFalse(result["activation_allowed"])
    def test_identity_links_and_viewport_diversity(self):
        def extended(ordinal,width,consumer):
            fields=row(ordinal).split(",");fields[12]=str(width)
            return ",".join(fields+["0","0",""]*3+[str(consumer)])
        with tempfile.TemporaryDirectory() as t:
            p=Path(t)/"report.camera.csv"
            p.write_text(",".join(IDENTITY_COLUMNS)+"\n"+extended(10,160,15)+"\n"+extended(11,128,0)+"\n")
            frames=[{"presentation_interval":1,"command_ordinal":15,"scene":[160,90],"match":1,
                     "motion_scene_geometry":"smaller_candidate","draw":{"nonempty_submission":True}}]
            result=analyze_camera_inventory(p,{"frames":frames})
            self.assertEqual(len(result["samples"]),2)
            self.assertEqual(result["scene_identity_links"][0]["observation_index"],0)
            self.assertFalse(result["scene_identity_links"][0]["last_writer_verified"])
            self.assertFalse(result["activation_allowed"])
            with self.assertRaises(ValueError):analyze_camera_inventory(p,{"frames":[]})
            p.write_text(",".join(IDENTITY_COLUMNS)+"\n"+extended(10,160,0)+"\n"+extended(11,160,0)+"\n")
            with self.assertRaises(ValueError):analyze_camera_inventory(p,{"frames":[]})
    def test_fc4_layout_unused_projection(self):
        from analyze_camera_samples import LAYOUT_COLUMNS
        fields=row(storage=3).split(",")
        fields[3]="0";fields[4]="480";fields[6]="928";fields[8]="58"
        fields+=["352","3",fields[16],"704","3",fields[16],"768","3",fields[16],"0","1","0","1","4"]
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"camera.csv"
            p.write_text(",".join(LAYOUT_COLUMNS)+"\n"+",".join(fields)+"\n")
            a=analyze_camera_inventory(p,{"frames":[]})
            self.assertEqual(a["samples"][0]["rdef_used_mask"],4)
            self.assertFalse(a["samples"][0]["projection_declared_used"])
            self.assertTrue(a["samples"][0]["unused_fields_may_be_uninitialized"])
            self.assertFalse(a["activation_allowed"])
            fields[4]="464";p.write_text(",".join(LAYOUT_COLUMNS)+"\n"+",".join(fields)+"\n")
            with self.assertRaises(ValueError):analyze_camera_inventory(p,{"frames":[]})
    def test_camera_without_viewport(self):
        from analyze_camera_samples import SELECTION_COLUMNS
        fields=row(storage=3).split(",");fields[3]="0";fields[4]="480";fields[6]="928";fields[8]="58";fields[10:16]=["0"]*6
        fields+=["352","3",fields[16],"704","3",fields[16],"768","3",fields[16],"0","0","0","1","4","2"]
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"camera.csv";p.write_text(",".join(SELECTION_COLUMNS)+"\n"+",".join(fields)+"\n")
            a=analyze_camera_inventory(p,{"frames":[]})["samples"][0]
            self.assertEqual(a["viewport_selection"],2);self.assertEqual(a["projection_candidates"],[])
            self.assertFalse(a["main_camera_verified"])
            fields[12]="128";p.write_text(",".join(SELECTION_COLUMNS)+"\n"+",".join(fields)+"\n")
            with self.assertRaises(ValueError):analyze_camera_inventory(p,{"frames":[]})
    def test_focused_depth_identity(self):
        from analyze_camera_samples import DEPTH_COLUMNS
        fields=row(storage=3).split(",");fields[3]="0";fields[4]="480";fields[6]="960";fields[8]="60"
        fields+=["352","3",fields[16],"704","3",fields[16],"768","3",fields[16],"0","5","0","1","4","1","2560","1440","19","1","20"]
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"camera.csv"
            def write():p.write_text(",".join(DEPTH_COLUMNS)+"\n"+",".join(fields)+"\n")
            write();result=analyze_camera_inventory(p,{"frames":[]})
            self.assertEqual(result["depth_identity_links"][0]["consumer_ordinal"],20)
            self.assertFalse(result["main_camera_verified"])
            for samples in ("2","4"):
                fields[-2]=samples;write()
                ms=analyze_camera_inventory(p,{"frames":[]})
                self.assertEqual(ms["depth_identity_links"][0]["depth_descriptor"],[2560,1440,19,int(samples)])
                self.assertFalse(ms["activation_allowed"])
            fields[-2]="3";write()
            with self.assertRaises(ValueError):analyze_camera_inventory(p,{"frames":[]})
            fields[-2]="1"
            fields[-1]="10";write()
            with self.assertRaises(ValueError):analyze_camera_inventory(p,{"frames":[]})
    def test_real_fc4_reverse_z_projection(self):
        from analyze_camera_samples import candidate,decode_matrix,inverse_residual,rotation_lead
        p=decode_matrix("3fc8eb740000000000000000000000000000000040329868000000000000000000000000000000003751b7c43dcccd750000000000000000bf80000000000000",3)
        inv=decode_matrix("3f23170a000000000000000000000000000000003eb779eb0000000000000000000000000000000000000000bf8000000000000000000000411fff7d3903126f",3)
        vr=decode_matrix("bec906b7bfc287d83bebbb11000000003e6b8fbabd3d837b4031f67d00000000b74a505e3651671e358cdd933dcccd753f76f64fbe7f9d8ebdabf3ec00000000",3)
        h=candidate(p,[0,0,2560,1440,0,1])
        self.assertEqual(h["view_z_sign_candidate"],-1)
        self.assertTrue(h["reversed_z_candidate"])
        self.assertAlmostEqual(h["near_candidate"],.1,places=6)
        self.assertAlmostEqual(h["far_candidate"],8000,places=2)
        self.assertTrue(h["viewport_aspect_matches"])
        self.assertLess(inverse_residual(p,inv),1e-6)
        self.assertTrue(rotation_lead(inv,vr,"row_vector")["rotation_only_consistent"])
        vr[3][0]=1
        self.assertFalse(rotation_lead(inv,vr,"row_vector")["rotation_only_consistent"])
    def test_negative_z_forward_and_offset(self):
        from analyze_camera_samples import candidate
        p=[[1.125,0,0,0],[0,2,0,0],[.00625,0,-100/99,-1],[0,0,-100/99,0]]
        h=candidate(p,[0,0,160,90,0,1])
        self.assertFalse(h["reversed_z_candidate"])
        self.assertAlmostEqual(h["near_candidate"],1)
        self.assertAlmostEqual(h["far_candidate"],100)
        self.assertAlmostEqual(h["center_offset_pixels_candidate"][0],-.5)
    def test_full_camera_fields(self):
        from analyze_camera_samples import FULL_COLUMNS,FULL_FIELDS
        def words(values):return "".join(f"{struct.unpack('<I',struct.pack('<f',x))[0]:08x}" for x in values)
        fields=row(storage=3).split(",");fields[3]="0";fields[4]="480";fields[6]="960";fields[8]="60"
        fields+=["352","3",fields[16],"704","3",fields[16],"768","3",fields[16],"0","5","0","1","4","1","160","90","19","1","20"]
        identity=words([float(i%5==0) for i in range(16)])
        raw=identity+identity+fields[16]+words([0.]*38)
        fields+=["1","2048",raw]
        self.assertEqual(sum(f[2] for f in FULL_FIELDS),86)
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"camera.csv"
            def write():p.write_text(",".join(FULL_COLUMNS)+"\n"+",".join(fields)+"\n")
            write();a=analyze_camera_inventory(p,{"frames":[]});sample=a["samples"][0]
            self.assertTrue(sample["full_camera_fields"]["_ViewportSize"]["declared_used"])
            self.assertTrue(sample["projection_candidates"][0]["full_camera_lead"]["matrix_chain_consistent"])
            h=sample["projection_candidates"][0]
            self.assertNotIn("combined_projection_leads",h)
            self.assertEqual(len(h["ambiguous_viewport_matrix_leads"]),2)
            for lead in h["ambiguous_viewport_matrix_leads"]:
                self.assertFalse(lead["actual_raster_projection_verified"])
                self.assertFalse(lead["jitter_verified"])
            self.assertFalse(a["activation_allowed"])
            fields[32]="161";write()
            h=analyze_camera_inventory(p,{"frames":[]})["samples"][0]["projection_candidates"][0]
            self.assertNotIn("ambiguous_viewport_matrix_leads",h)
            fields[32]="160"
            fields[-1]=raw[:-8];write()
            with self.assertRaises(ValueError):analyze_camera_inventory(p,{"frames":[]})
    def test_independent_camera_fields(self):
        from analyze_camera_samples import decode_full,full_camera_leads
        raw="0"*688
        values=decode_full(True,1,1<<11,raw,(1<<11)|(1<<0))
        self.assertEqual(set(values),{"_InvViewMatrix","_ViewportSize"})
        self.assertIsNone(full_camera_leads(values,[[0.]*4]*4,"row_vector"))
        with self.assertRaises(ValueError):decode_full(True,1,1<<12,raw,1<<11)
        with self.assertRaises(ValueError):decode_full(True,1,0,raw[:-1]+"1",1<<11)
    def test_combined_projection_leads(self):
        from analyze_camera_samples import combined_projection_leads,product,transpose
        p=[[1.125,0,0,0],[0,2,0,0],[0,0,100/99,1],[0,0,-100/99,0]]
        view=[[0,1,0,0],[-1,0,0,0],[0,0,1,0],[10000,-20000,30000,1]]
        rot=[r[:] for r in view];rot[3]=[0,0,0,1]
        q=[r[:] for r in p];q[2][0]=.00625;q[2][1]=-.005
        full={"_ViewMatrix":{"values":view,"declared_used":False},
              "_ViewProjectionMatrix":{"values":product(view,q),"declared_used":True}}
        vp=[0,0,160,90,0,1]
        leads=combined_projection_leads(full,p,product(rot,q),vp,"row_vector",4)
        self.assertEqual(len(leads),2)
        for lead in leads:
            self.assertAlmostEqual(lead["center_offset_pixels_candidate"][0],.5)
            self.assertAlmostEqual(lead["center_offset_pixels_candidate"][1],.225)
            self.assertTrue(lead["declared_used"])
            self.assertFalse(lead["projection_declared_used"])
            self.assertFalse(lead["jitter_verified"])
        col={k:{**v,"values":transpose(v["values"])} for k,v in full.items()}
        self.assertEqual(combined_projection_leads(col,transpose(p),transpose(product(rot,q)),vp,"column_vector",4),leads)
        wrong=[r[:] for r in q];wrong[0][0]*=1.01
        self.assertEqual(combined_projection_leads({"_ViewMatrix":full["_ViewMatrix"]},p,product(rot,wrong),vp,"row_vector",4),[])
        full["_ViewProjectionMatrix"]["values"][3][0]+=100
        self.assertEqual(len(combined_projection_leads(full,p,None,vp,"row_vector",4)),0)
        view[0][0]=.1
        self.assertEqual(combined_projection_leads(full,p,product(rot,q),vp,"row_vector",4),[])
    def test_rotation_invariant_offcenter_pair(self):
        from analyze_camera_samples import rotation_projection_offset_pair,product,transpose
        for sign in (1,-1):
            p=[[1.125,0,0,0],[0,2,0,0],[0,0,-sign*.001,sign],[0,0,.1,0]]
            q=[r[:] for r in p];q[2][0]=sign*.12;q[2][1]=-sign*.13
            now=[r[:] for r in q];now[2][0]+=sign*.5*2/160;now[2][1]-=sign*.25*2/90
            rot=[[.8,0,.6,0],[0,1,0,0],[-.6,0,.8,0],[0,0,0,1]]
            other=[[0,1,0,0],[-1,0,0,0],[0,0,1,0],[0,0,0,1]]
            a,b=product(rot,now),product(other,q)
            vp=[0,0,160,90,0,1]
            result=rotation_projection_offset_pair(p,a,b,vp,"row_vector")
            self.assertIsNotNone(result)
            self.assertAlmostEqual(result["current_minus_previous_pixels"][0],.5)
            self.assertAlmostEqual(result["current_minus_previous_pixels"][1],.25)
            self.assertGreater(abs(result["previous_center_offset_pixels"][0]),1)
            self.assertFalse(result["previous_unjittered_verified"])
            self.assertFalse(result["jitter_verified"])
            self.assertEqual(result,rotation_projection_offset_pair(*map(transpose,(p,a,b)),vp,"column_vector"))
            wrong=[r[:] for r in q];wrong[0][0]*=1.01
            self.assertIsNone(rotation_projection_offset_pair(p,a,product(other,wrong),vp,"row_vector"))
            wrong=[r[:] for r in b];wrong[3][0]=.1
            self.assertIsNone(rotation_projection_offset_pair(p,a,wrong,vp,"row_vector"))
            self.assertIsNone(rotation_projection_offset_pair(p,a,None,vp,"row_vector"))

    def test_real_v053_combined_projection(self):
        import json
        from analyze_camera_samples import decode_full,decode_matrix,combined_projection_leads
        source=json.loads(Path(__file__).with_name("dunia-v053-focused.json").read_text())
        c=source["camera"]
        full=decode_full(True,1,c["full_used_mask"],c["full_hex"],c["full_present_mask"])
        leads=combined_projection_leads(full,decode_matrix(c["projection_hex"],3),None,
            [0,0,*source["extent"],0,1],"row_vector",None)
        self.assertEqual(len(leads),1)
        self.assertEqual(leads[0]["field"],"_ViewProjectionMatrix")
        self.assertLess(max(map(abs,leads[0]["center_offset_pixels_candidate"])),.0001)
        self.assertFalse(leads[0]["declared_used"])
        self.assertFalse(leads[0]["actual_raster_projection_verified"])
    def test_real_v053_reprojection(self):
        import json,struct
        from analyze_camera_samples import decode_matrix,decode_full,compare_reprojection_samples
        from analyze_runtime_report import analyze_surface_probe
        source=json.loads(Path(__file__).with_name("dunia-v053-focused.json").read_text())
        c=dict(source["camera"])
        c["projection_matrix_candidate"]=decode_matrix(c["projection_hex"],3)
        c["previous_viewrot_matrix_candidate"]=decode_matrix(c["previous_hex"],3)
        c["full_camera_fields"]=decode_full(True,1,c["full_used_mask"],c["full_hex"],c["full_present_mask"])
        motion=dict(source["motion"]);motion["matrix_words"]=list(struct.unpack("<16f",bytes.fromhex(motion["matrix_hex"])))
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"active.json";p.write_text(json.dumps({"surface_probe":source["surface"]}))
            surface=analyze_surface_probe(p)
            result=compare_reprojection_samples({"samples":[c]},motion,surface)
            self.assertLess(result["camera_candidates"][0]["max_matrix_error"],2e-6)
            self.assertEqual(result["sample_count"],9)
            self.assertLess(result["max_abs_error_render_pixels"],.025)
            self.assertFalse(result["activation_allowed"])
            motion["command_ordinal"]+=1
            self.assertIsNone(compare_reprojection_samples({"samples":[c]},motion,surface))
    def test_native_split_pair_scoped_comparison(self):
        from analyze_camera_samples import compare_reprojection_samples
        c={"samples":[{"depth_consumer_ordinal":11,"command_ordinal":10,"state":3,"layout_kind":1,
                       "viewport":[0,0,3840,2160,0,1],"depth_descriptor":[3840,2160,19,1]}]}
        raw=[float(i%5==0) for i in range(16)]
        m={"state":3,"command_ordinal":11,"matrix_words":raw}
        s={"state":3,"native_split":True,"ordinals":[10,11,12,0,0],"extent":[3840,2160],
           "pair_samples":[{"x":640,"y":360,"depth":.5,"motion":[0.,0.]}],"samples":None}
        r=compare_reprojection_samples(c,m,s)
        self.assertEqual(r["max_abs_error_render_pixels"],0.)
        self.assertFalse(r["nontrivial_motion_candidate"])
        self.assertFalse(r["fallback_branch_verified"])
        self.assertFalse(r["activation_allowed"])
        raw[3]=.02
        s["pair_samples"][0]["motion"]=[.01,0.]
        r=compare_reprojection_samples(c,m,s)
        self.assertLess(r["max_abs_error_render_pixels"],1e-10)
        self.assertTrue(r["nontrivial_motion_candidate"])
        s["incoming_motion_samples"]=[{"x":640,"y":360,"motion":[.01,0.]}]
        r=compare_reprojection_samples(c,m,s)
        self.assertEqual(r["incoming_branch_comparison"][0]["candidate_branch"],"object_passthrough")
        self.assertEqual(r["incoming_branch_comparison"][0]["error_render_pixels"],[0.,0.])
        self.assertFalse(r["same_frame_verified"])
        m["command_ordinal"]=12
        self.assertIsNone(compare_reprojection_samples(c,m,s))
    def test_native_fp16_quantization_candidates(self):
        from analyze_camera_samples import compare_reprojection_samples,fp16_candidates
        for value in (.01,-.01):
            nearest,truncated=fp16_candidates(value)
            self.assertLess(abs(truncated),abs(value))
            self.assertGreater(abs(nearest),abs(value))
        self.assertIsNone(fp16_candidates(float("inf")))
        self.assertIsNone(fp16_candidates(65505.))
        self.assertEqual(fp16_candidates(2**-26),(0.,0.))
        raw=[float(i%5==0) for i in range(16)]
        raw[3]=-.02
        m={"state":3,"command_ordinal":11,"matrix_words":raw}
        s={"state":3,"native_split":True,"ordinals":[10,11,12,0,0],"extent":[3840,2160],
           "pair_samples":[{"x":640,"y":360,"depth":.5,"motion":[fp16_candidates(-.01)[1],0.]}],
           "incoming_motion_samples":[{"x":640,"y":360,"motion":[0.,0.]}]}
        q=compare_reprojection_samples(None,m,s)["camera_fp16_quantization_candidates"]
        self.assertEqual(q,{"components":2,"nearest_matches":1,"toward_zero_matches":2,"actual_rounding_verified":False})
        s["incoming_motion_samples"][0]["motion"]=[.125,0.]
        q=compare_reprojection_samples(None,m,s)["camera_fp16_quantization_candidates"]
        self.assertEqual(q["components"],0)
    def test_native_branch_independent_depth_and_camera(self):
        from analyze_camera_samples import compare_reprojection_samples
        m={"state":3,"command_ordinal":11,"matrix_words":[0.]*16}
        s={"state":3,"native_split":True,"ordinals":[10,11,12,0,0],"extent":[3840,2160],
           "pair_samples":[{"x":640,"y":360,"depth":None,"motion":[.125,0.]},
                           {"x":1920,"y":360,"depth":.5,"motion":[.25,0.]},
                           {"x":3200,"y":360,"depth":.5,"motion":[0.,0.]}],
           "incoming_motion_samples":[{"x":640,"y":360,"motion":[.125,0.]},
                                      {"x":1920,"y":360,"motion":[.125,0.]},
                                      {"x":3200,"y":360,"motion":[0.,0.]}]}
        r=compare_reprojection_samples(None,m,s)
        self.assertEqual(r["linked_camera_ordinals"],[])
        self.assertEqual(r["sample_count"],0)
        self.assertIsNone(r["max_abs_error_render_pixels"])
        self.assertEqual(r["incoming_branch_summary"]["object_passthrough"]["sample_count"],2)
        self.assertEqual(r["incoming_branch_summary"]["object_passthrough"]["max_abs_error_render_pixels"],480.)
        self.assertTrue(r["incoming_branch_summary"]["object_passthrough"]["nontrivial_motion_candidate"])
        self.assertEqual(r["incoming_branch_summary"]["camera"]["sample_count"],0)
        self.assertFalse(r["activation_allowed"])
        m["matrix_words"]=[float(i%5==0) for i in range(16)]
        r=compare_reprojection_samples(None,m,s)
        self.assertTrue(r["fallback_residual_includes_hypothetical_object_pixels"])
        self.assertEqual(r["incoming_branch_summary"]["camera"]["sample_count"],1)
        self.assertEqual(r["incoming_branch_summary"]["camera"]["max_abs_error_render_pixels"],0.)
        self.assertEqual(r["incoming_branch_summary"]["object_passthrough"]["sample_count"],2)
        self.assertFalse(r["same_frame_verified"])
        m["command_ordinal"]=12
        self.assertIsNone(compare_reprojection_samples(None,m,s))
    def test_optional(self):
        with tempfile.TemporaryDirectory() as t:
            self.assertIsNone(analyze_camera_inventory(Path(t)/"missing",{"frames":[]}))
if __name__=="__main__":unittest.main()
