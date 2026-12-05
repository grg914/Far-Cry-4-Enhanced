import struct
import unittest
from analyze_runtime_report import analyze, candidate_roles_from_audit, load_candidate_roles

SHA = "0512721bb227d75f92113cc1cd2f873ff268d2fc6a7dbe6adc2f60f6b63cd696"
def desc(w, h, samples=1):
    return {"width": w, "height": h, "samples": samples, "format": 10}

def report():
    return {"schema": 1, "diagnostic_only": True, "constant_state": 3,
            "constant_sample": {"sha256": SHA, "hex": struct.pack("<28f", *range(28)).hex()},
            "frames": [{"sha256": SHA, "match": 1, "inputs": [desc(128, 72) for _ in range(5)],
                        "output": desc(128, 72), "depth_attachment": desc(0, 0, 0),
                        "backbuffer": desc(192, 108)}]}

class TestReport(unittest.TestCase):
    def test_camera_upload_comparison_scope(self):
        import json,tempfile
        from pathlib import Path
        from analyze_runtime_report import analyze_camera_uploads
        raw={"enabled":True,"maps":2,"copies":1,"published":1,"rejected":1,
             "samples":[{"command_ordinal":7,"state":2}],"write_coverage_verified":False,"activation_allowed":False}
        camera={"samples":[{"command_ordinal":7,"state":3,"layout_kind":1}]}
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/"active.json"
            def write():path.write_text(json.dumps({"camera_stats":{"upload_comparison":raw}}))
            write();out=analyze_camera_uploads(path,camera)
            self.assertEqual(out["matched"],1)
            self.assertFalse(out["fast_path_verified"])
            raw["samples"][0]["state"]=3;write()
            self.assertEqual(analyze_camera_uploads(path,camera)["different"],1)
            raw["samples"][0]["command_ordinal"]=8;write()
            with self.assertRaises(ValueError):analyze_camera_uploads(path,camera)
            raw["samples"][0]["command_ordinal"]=7;raw["activation_allowed"]=True;write()
            with self.assertRaises(ValueError):analyze_camera_uploads(path,camera)

    def test_decode(self):
        x = analyze(report(), {SHA})
        self.assertEqual(x["frames"][0]["geometry"], "smaller_candidate")
        self.assertEqual(x["constant_words"]["jitter_words"], [16.,17.,18.,19.])
        self.assertFalse(x["activation_allowed"])
    def test_padded_exact_constant_observation(self):
        from analyze_runtime_report import PADDED_TEMPORAL_DIGEST
        x=report();f=x["frames"][0]
        f.update(sha256=PADDED_TEMPORAL_DIGEST,draw_ordinal=5,presentation_interval=1,constant_capture_submitted=True,constant_bytes=128)
        x["constant_sample"].update(sha256=PADDED_TEMPORAL_DIGEST,observation_index=0)
        self.assertIsNotNone(analyze(x,{PADDED_TEMPORAL_DIGEST})["constant_words"])
        f["sha256"]=SHA;x["constant_sample"]["sha256"]=SHA
        with self.assertRaises(ValueError):analyze(x,{SHA})
    def test_exact_constant_observation(self):
        import copy
        x=report()
        f=x["frames"][0]
        f.update(draw_ordinal=5,presentation_interval=1,constant_capture_submitted=False,constant_bytes=112)
        other=copy.deepcopy(f)
        other.update(draw_ordinal=9,presentation_interval=2,constant_capture_submitted=True)
        x["frames"].append(other)
        x["constant_sample"]["observation_index"]=1
        result=analyze(x,{SHA})
        self.assertEqual(result["constant_words"]["observation_index"],1)
        self.assertEqual(result["constant_words"]["presentation_interval"],2)
        x["constant_sample"]["observation_index"]=0
        with self.assertRaises(ValueError):analyze(x,{SHA})
        x["constant_sample"]["observation_index"]=1
        other["draw_ordinal"]=5
        with self.assertRaises(ValueError):analyze(x,{SHA})
        other["draw_ordinal"]=9;other["presentation_interval"]=0
        with self.assertRaises(ValueError):analyze(x,{SHA})
    def test_compute_inventory_join(self):
        from analyze_runtime_report import analyze_compute_inventory, COMPUTE_COLUMNS
        from pathlib import Path
        import tempfile
        x=report()
        x["frames"][0].update(draw_ordinal=10,command_ordinal=15,compute_producer=dict(sha256=SHA,command_ordinal=12,depth_identity_match=True))
        a=analyze(x,{SHA})
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"report.json.compute.csv"
            self.assertIsNone(analyze_compute_inventory(p,a))
            header=",".join(COMPUTE_COLUMNS)+"\n"
            row=SHA+",128,2,3,1,128,72,1,41,128,72,1,16,16,9,1\n"
            p.write_text(header+row+row,encoding="ascii")
            result=analyze_compute_inventory(p,a)
            self.assertEqual(result["identity_rows"],2)
            self.assertEqual(result["unique_hashes"],1)
            self.assertEqual(result["recorded_dispatches"],4)
            self.assertEqual(result["first_use_descriptor_candidates"],2)
            self.assertTrue(result["producer_links"][0]["inventory_has_submitted_digest"])
            self.assertFalse(result["producer_links"][0]["last_writer_verified"])
            self.assertFalse(result["activation_allowed"])
            p.write_text(header+row.replace(",128,2,",",128,0,"),encoding="ascii")
            with self.assertRaises(ValueError):analyze_compute_inventory(p,a)
            p.write_text(header+row.replace(",128,2,",",128,100001,"),encoding="ascii")
            with self.assertRaises(ValueError):analyze_compute_inventory(p,a)
    def test_compute_extended_bindings(self):
        from analyze_runtime_report import analyze_compute_inventory, COMPUTE_EXTENDED_COLUMNS
        from pathlib import Path
        import tempfile
        a=analyze(report(),{SHA})
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/'report.json.compute.csv'
            header=','.join(COMPUTE_EXTENDED_COLUMNS)+'\n'
            row=SHA+',128,1,-1,-2,0,0,0,0,0,0,0,0,240,135,1,16,16,1,7:3840:2160:2:34,0:3840:2160:1:34;2:3840:2160:1:41\n'
            p.write_text(header+row,encoding='ascii');v=analyze_compute_inventory(p,a)['first_use_bindings'][0]
            self.assertEqual(v['logical_dispatch_extent'],[3840,2160,1]);self.assertEqual(len(v['uavs']),2);self.assertFalse(v['binding_usage_verified'])
            for invalid in (row.replace('2:3840','0:3840'),row.replace('16,16,1,7:','1024,16,1,7:'),row.replace('7:3840','16:3840')):
                p.write_text(header+invalid,encoding='ascii')
                with self.assertRaises(ValueError):analyze_compute_inventory(p,a)
    def test_late_trace_backbuffer_metadata(self):
        from analyze_runtime_report import analyze_pass_trace
        import json,tempfile
        from pathlib import Path
        event=dict(segment=1,ordinal=1,stage="pixel",sha256=SHA,inputs=[[0,1,128,72,1,10]],outputs=[],backbuffer_rtv_mask=1,viewport_count=5)
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"active.json";trace=dict(schema=1,identity_dropped=0,events=[event]);p.write_text(json.dumps(dict(late_trace=trace)))
            a=analyze_pass_trace(p,"late_trace");self.assertEqual(a["backbuffer_draws"][0]["viewport_count"],5);self.assertFalse(a["activation_allowed"])
            event["backbuffer_rtv_mask"]=256;p.write_text(json.dumps(dict(late_trace=trace)))
            with self.assertRaises(ValueError):analyze_pass_trace(p,"late_trace")
    def test_precompose_color_leads(self):
        from analyze_runtime_report import precompose_color_leads
        key="127568d4e06916810b5e9825433de072a5143abc34afad2282910948414889e7"
        compose="130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5"
        def event(seg,n,sha,inputs,outputs):
            return dict(segment=seg,ordinal=n,stage="pixel",sha256=sha,inputs=inputs,outputs=outputs)
        v=[0,1,128,72,1,10];w=[2,1,128,72,1,10]
        a=event(1,10,key,[],[v]);b=event(1,12,compose,[w],[])
        r=precompose_color_leads([a,b])
        self.assertEqual(r["observations"][0]["role"],"bloom_history_and_log_luminance")
        self.assertEqual(r["compose_input_binding_leads"][0]["compose_input_slot"],2)
        self.assertFalse(r["sdk_exposure_verified"])
        self.assertFalse(r["activation_allowed"])
        self.assertEqual(precompose_color_leads([a,event(1,11,"a"*64,[],[v]),b])["compose_input_binding_leads"],[])
        self.assertEqual(precompose_color_leads([a,event(2,12,compose,[w],[])])["compose_input_binding_leads"],[])
    def test_native_fp16_writer_candidate(self):
        from analyze_runtime_report import precompose_color_leads
        writer="d1ae1b5e2af45a024b1316508d73e05fb5e60315fa1c43516f2aee071d34ed9c"
        compose="130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5"
        out=[0,7,3840,2160,1,10]
        a=dict(segment=1,ordinal=10,stage="pixel",sha256=writer,inputs=[],outputs=[out])
        b=dict(segment=1,ordinal=20,stage="pixel",sha256=compose,inputs=[out],outputs=[])
        result=precompose_color_leads([a,b])
        self.assertEqual(result["observations"][0]["role"],"native_fp16_writer_candidate")
        self.assertEqual(result["compose_input_binding_leads"][0]["producer_sha256"],writer)
        self.assertFalse(result["compose_input_binding_leads"][0]["last_writer_verified"])
        self.assertFalse(result["scene_encoding_verified"])
        self.assertFalse(result["activation_allowed"])
        other=dict(a,ordinal=15,sha256="a"*64)
        self.assertEqual(precompose_color_leads([a,other,b])["compose_input_binding_leads"],[])
        self.assertEqual(precompose_color_leads([a,dict(b,segment=2)])["compose_input_binding_leads"],[])
    def test_precompose_shared_scene_input(self):
        from analyze_runtime_report import precompose_color_leads
        scene="df5f15eb5c9363d32b3dc1a259f147ad1988d9f9e8de821d670accd1c4a3adc8"
        compose="130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5"
        def event(seg,n,sha,inputs,outputs):
            return dict(segment=seg,ordinal=n,stage="pixel",sha256=sha,inputs=inputs,outputs=outputs)
        v=[3,7,3840,2160,1,10];w=[0,7,3840,2160,1,10]
        a=event(1,10,scene,[v],[[0,8,3840,2160,1,10]])
        b=event(1,12,compose,[w],[])
        r=precompose_color_leads([a,b]);self.assertEqual(r["compose_input_binding_leads"],[])
        lead=r["shared_scene_input_leads"][0];self.assertEqual(lead["scene_copy_input_slot"],3)
        self.assertEqual(lead["resource_id"],7);self.assertFalse(lead["last_writer_verified"])
        self.assertFalse(r["activation_allowed"])
        for rows in ([a,event(2,12,compose,[w],[])],
                     [a,event(1,11,"a"*64,[],[w]),b],
                     [event(1,10,scene,[v],[w]),b],
                     [a,event(1,12,compose,[[0,7,3840,2160,1,87]],[])],
                     [a,event(1,12,compose,[[1,7,3840,2160,1,10]],[])]):
            self.assertEqual(precompose_color_leads(rows)["shared_scene_input_leads"],[])
        self.assertEqual(precompose_color_leads([b,a])["shared_scene_input_leads"],[])
    def test_pass_trace_identity_scope(self):
        from analyze_runtime_report import analyze_pass_trace
        import json,tempfile
        from pathlib import Path
        def event(seg,ordinal,stage,inputs,outputs):
            return dict(segment=seg,ordinal=ordinal,stage=stage,sha256=SHA,inputs=inputs,outputs=outputs)
        v=[0,1,128,72,1,41];w=[1,2,128,72,1,41]
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"active.json"
            trace=dict(schema=1,identity_dropped=0,events=[event(1,10,"compute",[],[v]),event(1,11,"pixel",[v,w],[]),event(2,12,"pixel",[v],[])])
            p.write_text(json.dumps(dict(pass_trace=trace)))
            a=analyze_pass_trace(p);self.assertEqual(len(a["links"]),1);self.assertFalse(a["links"][0]["last_writer_verified"])
            p.write_text(json.dumps(dict(discovery_trace=trace)))
            self.assertIsNone(analyze_pass_trace(p));self.assertEqual(analyze_pass_trace(p,"discovery_trace")["event_count"],3)
            trace["layouts"]=[dict(sha256=SHA,stage="compute",available=True,truncated=False,bindings=[dict(name="Depth",type=2,slot=0,count=1,dimension=6,return_type=5)])]
            p.write_text(json.dumps(dict(pass_trace=trace)));self.assertEqual(analyze_pass_trace(p)["layouts"][0]["bindings"][0]["name"],"Depth")
            trace["events"][1]["inputs"]=[[0,1,64,72,1,41]]
            p.write_text(json.dumps(dict(pass_trace=trace)))
            with self.assertRaises(ValueError):analyze_pass_trace(p)
    def test_publication_present_join(self):
        from analyze_runtime_report import analyze_pass_trace,FRAME_ROUTE_SHADERS
        from game_preflight import read_startup_rvas
        import copy,json,tempfile
        from pathlib import Path
        v=[0,5,3840,2160,2,87]
        producer=dict(segment=1,ordinal=10,stage="pixel",sha256=FRAME_ROUTE_SHADERS["compose"],
                      inputs=[],outputs=[v],backbuffer_rtv_mask=0,draw=[1,4,1,0,0,0])
        resolve=dict(segment=1,ordinal=11,stage="pixel",
                     sha256="e1be180844d58da6459ac83ba031cbe6284c28eba1a70145b8eff58d9509c5e2",
                     inputs=[v],outputs=[],backbuffer_rtv_mask=1,draw=[1,4,1,0,0,0],startup_present_seq=38)
        raw=dict(capture_pid=42,capture_tid=9,pass_trace=dict(schema=1,identity_dropped=0,events=[producer,resolve]))
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"report.active.json";startup=Path(tmp)/"report.startup.csv"
            startup.write_text("seq,event,pid,tid,chain_id,flags,caller_module,return_rva\n"
                               "37,capture_followed,42,9,3,0,unknown,0\n"
                               "38,publication_present,42,9,3,0,fc64,1665935\n")
            rows=read_startup_rvas(startup)
            def run(data=raw,records=rows):
                p.write_text(json.dumps(data))
                return analyze_pass_trace(p,startup_rows=records)["publication_present_links"]
            valid=run()
            self.assertEqual(valid["status"],"consistent_selected_chain_binding")
            self.assertEqual(valid["links"][0]["chain_id"],3)
            self.assertEqual(valid["links"][0]["publication_kind"],"msaa_2x_resolve")
            self.assertEqual(valid["links"][0]["source_samples"],2)
            mono=copy.deepcopy(raw)
            mp,mc=mono["pass_trace"]["events"]
            mp["outputs"]=[[0,5,3840,2160,1,87]];mc["inputs"]=[[0,5,3840,2160,1,87]]
            mc["sha256"]=FRAME_ROUTE_SHADERS["copy"]
            single=run(mono)
            self.assertEqual(single["links"][0]["publication_kind"],"single_sample_blit")
            self.assertEqual(single["links"][0]["source_samples"],1)
            self.assertFalse(single["activation_allowed"])
            for invalid_sha in (resolve["sha256"],SHA):
                bad=copy.deepcopy(mono);bad["pass_trace"]["events"][1]["sha256"]=invalid_sha
                with self.assertRaises(ValueError):run(bad)
            bad=copy.deepcopy(raw);bad["pass_trace"]["events"][1]["sha256"]=FRAME_ROUTE_SHADERS["copy"]
            with self.assertRaises(ValueError):run(bad)
            self.assertFalse(valid["primary_chain_verified"])
            self.assertFalse(valid["activation_allowed"])
            self.assertEqual(run(records=None)["status"],"sidecar_or_identity_missing")
            old=copy.deepcopy(raw);old.pop("capture_pid");old.pop("capture_tid")
            self.assertEqual(run(old)["status"],"sidecar_or_identity_missing")
            for field,value in (("event","present_success"),("flags",1),("chain_id",2),("pid",43),("tid",8)):
                bad=copy.deepcopy(rows);bad[1][field]=value
                with self.subTest(field=field),self.assertRaises(ValueError):run(records=bad)
            for field,value in (("startup_present_seq",True),("ordinal",12),("backbuffer_rtv_mask",0),
                                ("inputs",[[0,6,3840,2160,2,87]]),("draw",[1,3,1,0,0,0])):
                bad=copy.deepcopy(raw);bad["pass_trace"]["events"][1][field]=value
                with self.subTest(field=field),self.assertRaises(ValueError):run(bad)
            bad=copy.deepcopy(raw);bad["pass_trace"]["identity_dropped"]=1
            with self.assertRaises(ValueError):run(bad)
            old=copy.deepcopy(raw);old["pass_trace"]["events"][1].pop("startup_present_seq")
            self.assertEqual(run(old)["status"],"not_observed")
    def test_consumer_links(self):
        x=report();f=x["frames"][0]
        f.update(draw_ordinal=10,command_ordinal=15,draw=dict(kind=1,elements=3,instances=1))
        x["consumer_links"]=[dict(producer_ordinal=15,consumer_ordinal=18,sha256=SHA,input_slot=0,source=desc(128,72),target=desc(192,108))]
        a=analyze(x,{SHA})
        self.assertEqual(a["evidence_summary"]["full_display_consumer_candidates"],1)
        self.assertFalse(a["consumer_links"][0]["last_writer_verified"])
        self.assertFalse(a["consumer_links"][0]["hud_boundary_verified"])
        x["consumer_links"][0]["source"]=desc(64,36)
        with self.assertRaises(ValueError):analyze(x,{SHA})
    def test_pixel_prepass(self):
        x=report()
        prepass_sha="886924cd7ab3bd22689b241ee0fc7b8548ff268a9a720a9bd8255059815579b7"
        x["frames"][0].update(draw_ordinal=10,command_ordinal=15,pixel_prepass=dict(sha256=prepass_sha,command_ordinal=12,matched_input=1),
                             constant_bytes=112,constant_capture_submitted=True)
        x["constant_sample"]["observation_index"]=0
        a=analyze(x,{SHA})
        self.assertEqual(a["frames"][0]["sha256"],SHA)
        self.assertEqual(a["frames"][0]["pixel_prepass"]["sha256"],prepass_sha)
        self.assertEqual(a["constant_words"]["sha256"],SHA)
        self.assertTrue(a["frames"][0]["audited_constant_layout"])
        # The producer's digest cannot authorize a capture for a different pass.
        with self.assertRaises(ValueError):analyze(x,{prepass_sha})
        self.assertEqual(a["evidence_summary"]["pixel_prepass_candidate_indices"],[0])
        self.assertEqual(a["frames"][0]["pixel_prepass"]["matched_input"],"motion")
        self.assertFalse(a["frames"][0]["pixel_prepass"]["write_provenance_verified"])
        x["frames"][0]["pixel_prepass"]["matched_input"]=3
        with self.assertRaises(ValueError):analyze(x,{SHA})
    def test_upstream_depth_without_direct_depth_slot(self):
        x=report();f=x["frames"][0]
        f.update(draw_ordinal=10,command_ordinal=15,pixel_prepass=dict(sha256="a"*64,command_ordinal=12,matched_input=1,
                 depth_input=desc(128,72),motion_input=desc(128,72),output=desc(128,72)))
        a=analyze(x,{SHA})
        self.assertIsNone(a["frames"][0]["pass_geometry"])
        self.assertEqual(a["evidence_summary"]["upstream_depth_extent_candidate_indices"],[0])
        u=a["frames"][0]["pixel_prepass"]["upstream_descriptors"]
        self.assertTrue(u["depth_matches_scene_extent"])
        self.assertFalse(u["depth_encoding_verified"])
        self.assertFalse(a["activation_allowed"])
        f["pixel_prepass"]["depth_input"]=desc(64,36)
        self.assertEqual(analyze(x,{SHA})["evidence_summary"]["upstream_depth_extent_candidate_indices"],[])
        f["pixel_prepass"]["output"]=desc(64,36)
        with self.assertRaises(ValueError):analyze(x,{SHA})
        f["pixel_prepass"]["output"]=desc(128,72)
        del f["pixel_prepass"]["motion_input"]
        with self.assertRaises(ValueError):analyze(x,{SHA})
        del f["pixel_prepass"]
        f["compute_producer"]=dict(sha256="b"*64,command_ordinal=11,depth_identity_match=False,
                                    depth_input=desc(128,72),output=desc(128,72))
        self.assertEqual(analyze(x,{SHA})["evidence_summary"]["upstream_depth_extent_candidate_indices"],[0])
    def test_compute_identity_candidate(self):
        x=report()
        f=x["frames"][0]
        f.update(draw_ordinal=10,command_ordinal=15,compute_producer=dict(sha256=SHA,command_ordinal=12,depth_identity_match=True))
        a=analyze(x,{SHA})
        self.assertEqual(a["evidence_summary"]["compute_identity_candidate_indices"],[0])
        self.assertTrue(a["frames"][0]["compute_producer"]["resource_identity_match"])
        self.assertFalse(a["frames"][0]["compute_producer"]["write_provenance_verified"])
        f["compute_producer"]["command_ordinal"]=15
        with self.assertRaises(ValueError):analyze(x,{SHA})
    def test_partial_candidate(self):
        sha = "91ae2cd5bba4515b3f24525ae046e20b6361213012783f4c10f3c593880bfb20"
        x=report()
        x["constant_sample"]["sha256"]=sha
        x["frames"][0]["sha256"]=sha
        x["frames"][0]["inputs"][1]=desc(0,0,0)
        x["frames"][0]["inputs"][3]=desc(0,0,0)
        result=analyze(x,{sha})
        self.assertEqual(result["frames"][0]["geometry"],"missing")
        self.assertEqual(result["frames"][0]["motion_scene_geometry"],"smaller_candidate")
        self.assertIsNotNone(result["constant_words"])
        self.assertFalse(result["activation_allowed"])
    def test_partial_reflection_only(self):
        x=report();x["constant_state"]=1;x["constant_sample"]=None
        x["frames"][0]["match"]=2
        x["frames"][0]["inputs"][1]=desc(0,0,0)
        x["frames"][0]["inputs"][3]=desc(0,0,0)
        result=analyze(x,set())
        self.assertEqual(result["frames"][0]["geometry"],"missing")
        self.assertEqual(result["frames"][0]["motion_scene_geometry"],"smaller_candidate")
        self.assertFalse(result["activation_allowed"])
        x["frames"][0]["inputs"][0]=desc(64,36)
        self.assertEqual(analyze(x,set())["frames"][0]["motion_scene_geometry"],"inconsistent")
    def test_pass_geometry(self):
        x=report();f=x["frames"][0]
        self.assertIsNone(analyze(x,{SHA})["frames"][0]["pass_geometry"])
        f["pass_geometry"]=dict(sampled_depth_slot=8,sampled_depth=desc(128,72),render_target_count=1,
                                viewport_count=1,viewport=[0,0,128,72,0,1])
        g=analyze(x,{SHA})["frames"][0]["pass_geometry"]
        self.assertTrue(g["sampled_depth_matches_scene"])
        self.assertTrue(g["full_target_viewport"])
        self.assertEqual(g["target_extent"],"scene_size")
        self.assertFalse(g["semantics_verified"])
        f["pass_geometry"]["viewport"][0]=2
        self.assertFalse(analyze(x,{SHA})["frames"][0]["pass_geometry"]["full_target_viewport"])
        f["pass_geometry"]["sampled_depth_slot"]=-2
        with self.assertRaises(ValueError):analyze(x,{SHA})
    def test_draw_metadata(self):
        x=report();f=x["frames"][0]
        self.assertIsNone(analyze(x,{SHA})["frames"][0]["draw"])
        f["draw"]=dict(kind=4,elements=6,instances=3)
        d=analyze(x,{SHA})["frames"][0]["draw"]
        self.assertEqual(d["kind"],"draw_indexed_instanced")
        self.assertTrue(d["nonempty_submission"])
        self.assertFalse(d["gpu_execution_verified"])
        f["draw"]["instances"]=0
        self.assertFalse(analyze(x,{SHA})["frames"][0]["draw"]["nonempty_submission"])
        f["draw"]["kind"]=1
        with self.assertRaises(ValueError):analyze(x,{SHA})
    def test_evidence_summary_same_observation(self):
        x=report();f=x["frames"][0]
        f["output"]=desc(192,108)
        f["draw"]=dict(kind=1,elements=3,instances=1)
        f["pass_geometry"]=dict(sampled_depth_slot=8,sampled_depth=desc(128,72),render_target_count=1,
                                viewport_count=1,viewport=[0,0,192,108,0,1])
        result=analyze(x,{SHA})
        self.assertEqual(result["evidence_summary"]["descriptor_candidate_indices"],[0])
        self.assertFalse(result["evidence_summary"]["activation_allowed"])
        self.assertIn("rtx_reconstruction",result["evidence_summary"]["blocking_verifications"])
        import copy
        other=copy.deepcopy(f)
        f["pass_geometry"]["sampled_depth"]=desc(64,36)
        other["draw"]["elements"]=0
        x["frames"].append(other)
        self.assertEqual(analyze(x,{SHA})["evidence_summary"]["descriptor_candidate_indices"],[])
    def test_candidate_usage(self):
        x=report()
        self.assertIsNone(analyze(x,{SHA})["candidate_usage"])
        rows=[dict(sha256=SHA,created=1,bindings=3,draw_episodes=2)]
        x["candidate_usage"]=dict(binding_budget=1000000,binding_episodes=30,registry_dropped=0,rows=rows)
        u=analyze(x,{SHA})["candidate_usage"]
        self.assertEqual(u["draw_hashes"],[SHA])
        self.assertFalse(u["activation_allowed"])
        rows.append(rows[0].copy())
        with self.assertRaises(ValueError):analyze(x,{SHA})
        rows.pop();rows[0]["draw_episodes"]=4
        with self.assertRaises(ValueError):analyze(x,{SHA})
    def test_candidate_role_mapping(self):
        x=report()
        x["candidate_usage"]=dict(binding_budget=1000000,binding_episodes=30,registry_dropped=0,
                                  rows=[dict(sha256=SHA,created=1,bindings=3,draw_episodes=2)])
        u=analyze(x,{SHA},{SHA:["motion_candidate","temporal_scene"]})["candidate_usage"]
        self.assertTrue(u["registry_consistent"])
        self.assertEqual(u["submitted_by_static_role"]["motion_candidate"],[SHA])
        self.assertEqual(u["submitted_by_static_role"]["depth_candidate"],[])
        self.assertFalse(u["submitted_candidates"][0]["semantics_verified"])
        self.assertFalse(analyze(x,{SHA},{"a"*64:["depth_candidate"]})["candidate_usage"]["registry_consistent"])
        with self.assertRaises(ValueError):analyze(x,{SHA},{SHA:["not_a_role"]})
        import tempfile,json
        from pathlib import Path
        with tempfile.TemporaryDirectory() as tmp:
            folder=Path(tmp)
            self.assertIsNone(load_candidate_roles(folder))
            (folder/"candidate-roles.json").write_text(json.dumps({SHA:["motion_candidate"]}))
            self.assertEqual(load_candidate_roles(folder),{SHA:["motion_candidate"]})
    def test_candidate_registry_matches_audit(self):
        import json,re
        from pathlib import Path
        root=Path(__file__).resolve().parent.parent
        data=json.loads((root/"audit/native-pipeline-evidence.json").read_text())
        labels={"motion_candidate","temporal_scene","depth_candidate","smaa_candidate"}
        expected=sorted({x["sha256"] for x in data["candidates"] if x["stage"]=="pixel" and labels.intersection(x["labels"])})
        actual=re.findall(r'"([0-9a-f]{64})"',(root/"native-runtime/candidate_usage.hpp").read_text())
        self.assertEqual(actual,expected)
        self.assertEqual(sorted(candidate_roles_from_audit(data)),expected)
    def test_txaa_usage(self):
        x=report()
        self.assertIsNone(analyze(x,{SHA})["txaa_usage"])
        modes=[dict(mode=i,created=1,bindings=0,draw_episodes=0) for i in range(12)]
        modes[5].update(bindings=4,draw_episodes=0)
        modes[10].update(bindings=3,draw_episodes=2)
        x["txaa_usage"]=dict(binding_budget=100000,binding_episodes=100000,registry_dropped=0,modes=modes)
        u=analyze(x,{SHA})["txaa_usage"]
        self.assertEqual(u["created_modes"],list(range(12)))
        self.assertEqual(u["bound_modes"],[5,10])
        self.assertEqual(u["draw_modes"],[10])
        self.assertEqual(u["difference_draw_modes"],[10])
        self.assertTrue(u["budget_exhausted"])
        self.assertFalse(u["activation_allowed"])
        modes[10]["draw_episodes"]=4
        with self.assertRaises(ValueError):analyze(x,{SHA})
    def test_bad_sample(self):
        x = report(); x["constant_sample"]["hex"] = "ff"
        with self.assertRaises(ValueError): analyze(x, {SHA})
    def test_multisampled_motion_is_not_missing(self):
        x=report()
        x["constant_sample"]=None;x["constant_state"]=1
        x["frames"][0]["inputs"][0]=desc(128,72,4)
        result=analyze(x,{SHA})
        self.assertEqual(result["frames"][0]["geometry"],"multisampled")
        self.assertEqual(result["frames"][0]["motion_scene_geometry"],"multisampled")
        self.assertEqual(result["evidence_summary"]["multisampled_motion_scene_observation_indices"],[0])
        self.assertEqual(result["evidence_summary"]["descriptor_candidate_indices"],[])
        self.assertFalse(result["activation_allowed"])
    def test_mismatch(self):
        x = report(); x["frames"][0]["inputs"][1] = desc(64, 36)
        self.assertEqual(analyze(x, {SHA})["frames"][0]["geometry"], "inconsistent")
    def test_unverified_layout(self):
        with self.assertRaises(ValueError): analyze(report(), set())
    def test_failed_capture_before_or_after_submission(self):
        x=report()
        x["constant_sample"]=None;x["constant_state"]=4
        f=x["frames"][0]
        f.update(draw_ordinal=5,constant_bytes=112,constant_capture_submitted=False)
        self.assertIsNone(analyze(x,{SHA})["constant_words"])
        f["constant_capture_submitted"]=True
        self.assertIsNone(analyze(x,{SHA})["constant_words"])
        x["constant_state"]=1
        with self.assertRaises(ValueError):analyze(x,{SHA})
        f["constant_capture_submitted"]=False
        x["constant_state"]=2
        with self.assertRaises(ValueError):analyze(x,{SHA})
    def test_motion_matrix_sidecar(self):
        import tempfile,json,struct
        from pathlib import Path
        from analyze_runtime_report import analyze_motion_matrix_sample,MOTION_MATRIX_DIGEST
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"active.json";s=dict(state=3,command_ordinal=12,buffer_bytes=128,sha256=MOTION_MATRIX_DIGEST,matrix_hex=struct.pack("<16f",*range(16)).hex())
            p.write_text(json.dumps(dict(motion_matrix_sample=s)))
            a=analyze_motion_matrix_sample(p);self.assertEqual(a["matrix_words"],list(range(16)));self.assertFalse(a["activation_allowed"])
            for key,value in (("sha256","a"*64),("command_ordinal",0),("buffer_bytes",144),("state",2)):
                bad=dict(s);bad[key]=value;p.write_text(json.dumps(dict(motion_matrix_sample=bad)))
                with self.assertRaises(ValueError):analyze_motion_matrix_sample(p)
    def test_motion_binding_join(self):
        from analyze_runtime_report import analyze_motion_binding_join,MOTION_MATRIX_DIGEST
        import tempfile,json,copy
        from pathlib import Path
        sample=dict(state=3,command_ordinal=12)
        e=dict(segment=1,ordinal=12,stage="pixel",sha256=MOTION_MATRIX_DIGEST,
               inputs=[[0,1,3840,2160,1,41],[1,2,3840,2160,1,34]],
               outputs=[[0,3,3840,2160,1,34]])
        raw=dict(pass_trace=dict(schema=1,identity_dropped=0,events=[e]))
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"active.json"
            def run(r=raw,s=sample):
                p.write_text(json.dumps(r))
                return analyze_motion_binding_join(p,s)
            a=run()
            self.assertEqual(a["status"],"same_command_binding_candidates")
            self.assertTrue(a["binding"]["same_extent"])
            self.assertTrue(a["binding"]["single_sample"])
            self.assertFalse(a["activation_allowed"])
            self.assertFalse(a["actual_access_verified"])
            self.assertEqual(run(s=dict(state=1))["status"],"not_observed")
            self.assertEqual(run(s=dict(state=3,command_ordinal=13))["status"],"not_observed")
            bad=copy.deepcopy(raw);bad["pass_trace"]["events"][0]["outputs"][0][1]=2
            self.assertEqual(run(bad)["status"],"incomplete_or_aliased_bindings")
            bad=copy.deepcopy(raw);bad["pass_trace"]["events"][0]["sha256"]="a"*64
            with self.assertRaises(ValueError):run(bad)
            bad=copy.deepcopy(raw);bad["pass_trace"]["identity_dropped"]=1
            self.assertEqual(run(bad)["status"],"not_observed")
    def test_full_binding_route_cross_trace(self):
        from analyze_runtime_report import analyze_frame_routes,analyze_pass_trace,FRAME_ROUTE_SHADERS
        import tempfile,json,copy
        from pathlib import Path
        def v(slot,rid,fmt):return [slot,rid,128,72,1,fmt]
        def event(order,key,inputs,outputs,stage="pixel",mask=0):
            return dict(segment=1,ordinal=order,stage=stage,sha256=FRAME_ROUTE_SHADERS[key],inputs=inputs,outputs=outputs,backbuffer_rtv_mask=mask)
        exact=[event(10,"depth",[v(0,1,21)],[v(0,2,41)],"compute"),
               event(11,"motion",[v(0,1,21),v(1,3,34)],[v(0,4,34)]),
               event(12,"copy",[v(0,4,34)],[v(0,3,34)]),
               event(20,"anchor",[v(0,5,10),v(1,3,34)],[v(0,6,10)])]
        # Same anchor but completely different local IDs.
        late=[event(20,"anchor",[v(0,40,10),v(1,41,34)],[v(0,42,10)]),
              event(30,"compose",[v(0,40,10)],[v(0,43,87)]),
              event(31,"copy",[v(0,43,87)],[],mask=1)]
        def trace(events):return dict(schema=1,identity_dropped=0,events=events)
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"active.json"
            def analyze_route(a,b):
                p.write_text(json.dumps(dict(pass_trace=trace(a),late_trace=trace(b))))
                return analyze_frame_routes(p,analyze_pass_trace(p),analyze_pass_trace(p,"late_trace"))
            result=analyze_route(exact,late)
            self.assertEqual(len(result["routes"]),1);self.assertFalse(result["activation_allowed"])
            self.assertFalse(result["routes"][0]["hdr_encoding_verified"])
            for index,field,value in ((0,"ordinal",21),(1,"inputs",[v(0,44,10)]),(2,"backbuffer_rtv_mask",0)):
                bad=copy.deepcopy(late);bad[index][field]=value
                self.assertEqual(analyze_route(exact,bad)["routes"],[])
            bad=copy.deepcopy(exact);bad[2]["outputs"]=[v(0,7,34)]
            self.assertEqual(analyze_route(bad,late)["routes"],[])
            bad=copy.deepcopy(exact);bad.insert(3,event(13,"copy",[v(0,4,34)],[v(0,3,34)]))
            self.assertEqual(analyze_route(bad,late)["routes"],[])
    def test_surface_probe(self):
        from analyze_runtime_report import analyze_surface_probe
        import tempfile,json,struct
        from pathlib import Path
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"active.json"
            s=dict(state=3,width=2560,height=1440,attempts=1,rejections=0,ordinals=[10,11,12,20,30],depth_hex=struct.pack("<9f",*[.25]*9).hex(),motion_hex=struct.pack("<18e",*([-.125,.25]*9)).hex(),color_hex=struct.pack("<36e",*([.5,1,2,1]*9)).hex())
            def write():p.write_text(json.dumps(dict(surface_probe=s)))
            write();a=analyze_surface_probe(p)
            self.assertEqual(a["samples"][4],dict(x=1280,y=720,depth=.25,motion=[-.125,.25],color=[.5,1,2,1]))
            self.assertTrue(a["sampled_depth_in_unit_interval"]);self.assertFalse(a["dense_valid_verified"])
            self.assertFalse(a["activation_allowed"])
            s["write_leads"]=dict(draws=5,dispatches=1,depth=1,motion=1,color=0,
                                  expected_copy=1,truncated=False)
            write();a=analyze_surface_probe(p)
            self.assertEqual(a["write_binding_leads"]["motion"],1)
            self.assertFalse(a["write_binding_leads"]["last_writer_verified"])
            s["write_leads"]["expected_copy"]=2;write()
            with self.assertRaises(ValueError):analyze_surface_probe(p)
            s["write_leads"]["expected_copy"]=1;s["write_leads"]["dispatches"]=10002;write()
            with self.assertRaises(ValueError):analyze_surface_probe(p)
            del s["write_leads"]
            n=s["width"]*s["height"]
            s["dense"]=dict(state=3,pixels=n,depth_nonfinite=1,depth_out_of_range=0,
                depth_zero=2,motion_nonfinite=3,motion_zero=4,motion_half_max=5)
            write();a=analyze_surface_probe(p)
            self.assertFalse(a["dense_statistics"]["motion_all_finite"])
            self.assertFalse(a["dense_statistics"]["depth_all_finite_and_in_range"])
            self.assertFalse(a["dense_valid_verified"]);self.assertFalse(a["activation_allowed"])
            s["dense"]["pixels"]=n-1;write()
            with self.assertRaises(ValueError):analyze_surface_probe(p)
            s["dense"]["pixels"]=n;s["dense"]["motion_zero"]=n;write()
            with self.assertRaises(ValueError):analyze_surface_probe(p)
            s["dense"]={"state":4};write()
            self.assertEqual(analyze_surface_probe(p)["dense_statistics"],{"state":4})
            del s["dense"]
            s["depth_hex"]=struct.pack("<9f",*[float("nan")]*9).hex();write()
            self.assertFalse(analyze_surface_probe(p)["sampled_depth_in_unit_interval"])
            s["ordinals"]=[10,11,13,20,30];write()
            with self.assertRaises(ValueError):analyze_surface_probe(p)
            s["ordinals"]=[10,11,12,20,30];s["state"]=2;write()
            with self.assertRaises(ValueError):analyze_surface_probe(p)
    def test_native_split_surface(self):
        from analyze_runtime_report import analyze_surface_probe
        import tempfile,json,struct
        from pathlib import Path
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/"active.json"
            s=dict(state=3,width=3840,height=2160,attempts=2,rejections=0,ordinals=[10,11,12,0,0],
                native_split=True,depth_accepted=2,motion_accepted=1,copy_accepted=1,expired=1,
                color_state=3,color_attempts=1,color_ordinal=90,
                depth_hex=struct.pack("<9f",*[.25]*9).hex(),
                motion_hex=struct.pack("<18e",*([-.125,.25]*9)).hex(),
                color_hex=struct.pack("<36e",*([.5,1,2,1]*9)).hex())
            def write():p.write_text(json.dumps(dict(surface_probe=s)))
            write();a=analyze_surface_probe(p)
            self.assertIsNone(a["samples"]);self.assertFalse(a["same_frame_verified"])
            self.assertEqual(a["pair_samples"][4]["motion"],[-.125,.25])
            self.assertIsNone(a["incoming_motion_samples"])
            self.assertIsNone(a["observation_interval_lead"])
            self.assertIsNone(a["luminance_window_lead"])
            s["luminance_windows"]=dict(state=3,attempts=2,ordinal=89,buffer_bytes=928,
                hex=struct.pack("<8f",.5,0,0,0,2,0,0,0).hex())
            write();lum=analyze_surface_probe(p)["luminance_window_lead"]
            self.assertEqual(lum["float32_window_at_256"],[.5,0,0,0])
            self.assertEqual(lum["float32_window_at_320"],[2,0,0,0])
            self.assertFalse(lum["sdk_exposure_verified"])
            for key,value in (("ordinal",90),("buffer_bytes",320),("attempts",0),("state",2),("hex","00")):
                original=s["luminance_windows"][key];s["luminance_windows"][key]=value;write()
                with self.assertRaises(ValueError):analyze_surface_probe(p)
                s["luminance_windows"][key]=original
            del s["luminance_windows"];write()
            s.update(pair_interval=2,color_interval=3);write()
            self.assertFalse(analyze_surface_probe(p)["observation_interval_lead"]["same_observed_interval"])
            s["color_interval"]=2;write();lead=analyze_surface_probe(p)["observation_interval_lead"]
            self.assertTrue(lead["same_observed_interval"]);self.assertFalse(lead["actual_frame_verified"])
            for invalid in (0,1,True,-1):
                s["color_interval"]=invalid;write()
                with self.assertRaises(ValueError):analyze_surface_probe(p)
            del s["color_interval"];write()
            with self.assertRaises(ValueError):analyze_surface_probe(p)
            s["color_interval"]=2;write()
            s.update(incoming_motion_hex=struct.pack("<18e",*([.25,0]*9)).hex(),
                geometry_inspections=1,geometry_match_ordinal=9,geometry_match_sha256="3b202fdb2805d19301c6dacde9d8be1e772abc0c4a2711c7c383da5b49d7a449")
            write();a=analyze_surface_probe(p)
            self.assertEqual(a["incoming_motion_samples"][4]["motion"],[.25,0])
            self.assertFalse(a["geometry_motion_binding_lead"]["actual_write_verified"])
            s["geometry_sampling"]={"samplers":[[3,85,8,1,1,1,3204448256,0,1082130432]],
                                    "textures":[[7,1024,512,11,28,1,0xffffffff]]}
            write();sampling=analyze_surface_probe(p)["geometry_sampling_lead"]
            self.assertEqual(sampling["samplers"][0]["mip_lod_bias"],-.5)
            self.assertTrue(sampling["samplers"][0]["anisotropic_filter_candidate"])
            self.assertEqual(sampling["textures"][0]["view_mips"],10)
            self.assertFalse(sampling["sampler_texture_association_verified"])
            for side,idx,value in (("samplers",0,16),("samplers",2,17),("samplers",6,0x7fc00000),
                                   ("textures",5,11),("textures",6,12)):
                row=s["geometry_sampling"][side][0];old=row[idx];row[idx]=value;write()
                with self.assertRaises(ValueError):analyze_surface_probe(p)
                row[idx]=old
            del s["geometry_sampling"];write()
            n=3840*2160
            s["native_motion_pair"]=dict(state=3,pixels=n,input_nonfinite=1,input_zero=n-3,
                input_nonzero=2,nonzero_equal=2,nonzero_different=0,nonzero_output_nonfinite=0,
                peak_abs_half_x=0x3400,peak_abs_half_y=0x3000)
            write();pair=analyze_surface_probe(p)["native_motion_pair_statistics"]
            self.assertTrue(pair["nonzero_passthrough_candidate"])
            self.assertEqual(pair["peak_abs_render_pixels"],[960,270])
            self.assertFalse(pair["actual_object_motion_verified"])
            for key,value in (("input_zero",n),("nonzero_equal",3),("peak_abs_half_x",0x7c00),("pixels",n+1),("input_nonfinite",True)):
                old=s["native_motion_pair"][key];s["native_motion_pair"][key]=value;write()
                with self.assertRaises(ValueError):analyze_surface_probe(p)
                s["native_motion_pair"][key]=old
            s["native_motion_pair"].update(nonzero_equal=1,nonzero_different=1);write()
            self.assertFalse(analyze_surface_probe(p)["native_motion_pair_statistics"]["nonzero_passthrough_candidate"])
            del s["native_motion_pair"];write()
            s.update(geometry_constant_state=3,geometry_constant_copies=1,
                geometry_constants_hex=struct.pack("<6f",3840,2160,1/3840,1/2160,.25,-.125).hex())
            write();g=analyze_surface_probe(p)["geometry_pixel_constants"]
            self.assertTrue(g["matches_extent"]);self.assertEqual(g["motion_offsets"],[.25,-.125])
            self.assertEqual(g["ordinal"],9);self.assertFalse(g["jitter_verified"])
            s["geometry_binding"]={"result":1,"buffer_bytes":1024,"first_constant":0,"constant_count":4096}
            write();g=analyze_surface_probe(p)["geometry_pixel_constants"]
            self.assertEqual(g["binding_descriptor"]["buffer_bytes"],1024)
            s["geometry_inspections"]=2;s["geometry_constant_attempts"]=2;write()
            self.assertEqual(analyze_surface_probe(p)["geometry_pixel_constants"]["attempts"],2)
            for invalid in (0,3,33,True):
                s["geometry_constant_attempts"]=invalid;write()
                with self.assertRaises(ValueError):analyze_surface_probe(p)
            del s["geometry_constant_attempts"];s["geometry_inspections"]=1;write()
            for key,value in (("first_constant",16),("constant_count",53),("buffer_bytes",848),("result",2)):
                old=s["geometry_binding"][key];s["geometry_binding"][key]=value;write()
                with self.assertRaises(ValueError):analyze_surface_probe(p)
                s["geometry_binding"][key]=old
            del s["geometry_binding"];write()
            s["geometry_constant_copies"]=0;write()
            with self.assertRaises(ValueError):analyze_surface_probe(p)
            s["geometry_constant_copies"]=1;write()
            s["geometry_match_ordinal"]=10;write()
            with self.assertRaises(ValueError):analyze_surface_probe(p)
            s["geometry_match_ordinal"]=9;write()
            self.assertEqual(a["independent_color_samples"][4]["color"],[.5,1,2,1])
            self.assertFalse(a["activation_allowed"])
            s["ordinals"]=[10,11,13,0,0];write()
            with self.assertRaises(ValueError):analyze_surface_probe(p)
            s["ordinals"]=[10,11,12,0,0];s["color_state"]=2;write()
            with self.assertRaises(ValueError):analyze_surface_probe(p)
            del s["color_hex"];write();self.assertIsNone(analyze_surface_probe(p)["independent_color_samples"])
    def test_no_capture(self):
        x = report(); x["constant_state"] = 0; x["constant_sample"] = None
        self.assertIsNone(analyze(x, {SHA})["constant_words"])

if __name__ == "__main__":
    unittest.main()
