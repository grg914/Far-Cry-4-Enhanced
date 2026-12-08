import hashlib
import os
import xml.etree.ElementTree as ET
import json
import tempfile
import subprocess
import unittest
from pathlib import Path
from unittest.mock import patch, Mock
from diagnostic_session import NAMES, RECEIPT, install, uninstall, trigger, marker_for, guided, read_fps_setting, read_fps_mode, focused_environment, txaa_marker_for, require_closed

class TestSession(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.kit=Path(self.tmp.name)/"kit"; self.kit.mkdir()
        self.bin=Path(self.tmp.name)/"bin"; self.bin.mkdir()
        self.original=self.bin/"FC64.dll"; self.original.write_bytes(b"original")
        hashes={}
        for name in NAMES:
            data=name.encode()
            (self.kit/name).write_bytes(data); hashes[name]=hashlib.sha256(data).hexdigest()
        (self.kit/"manifest.json").write_text(json.dumps({"schema":1,"diagnostic_only":True,"files":hashes}))
    def install(self):
        return install(self.bin,self.kit,lambda _:{"static_checks_pass":True})
    def test_integration_bundle_missing_and_archive_allowlist(self):
        import zipfile
        from diagnostic_session import write_integration_archive,integration_archive_path,integration_coverage
        output=self.bin/"test.json";output.write_text("{}")
        trace=output.with_name(output.name+".camera.csv");trace.write_text("camera")
        result={"cleanup":"complete","log_inventory_final":True,"observation_mode":"native_temporal_samples",
                "analysis":{"surface_probe":{"native_split":True,"state":3,"ordinals":[10,11,12,0,0],
                    "native_motion_pair_statistics":{"state":3,"input_nonzero":2,"nonzero_passthrough_candidate":True}},
                    "motion_matrix_sample":{"state":3,"command_ordinal":11}}}
        coverage=integration_coverage(result)
        self.assertTrue(coverage["checks"]["nonzero_motion_observed"])
        self.assertTrue(coverage["checks"]["motion_matrix"])
        self.assertIn("geometry_ps_constants",coverage["missing"])
        self.assertFalse(coverage["activation_allowed"])
        self.assertFalse(coverage["final_integration_verified"])
        self.assertFalse(integration_coverage({})["all_listed_observations_present"])
        bundle=write_integration_archive(output,result)
        with zipfile.ZipFile(bundle["archive"]) as z:
            self.assertEqual(set(z.namelist()),{output.name,trace.name,"integration-coverage.json"})
            meta=json.loads(z.read("integration-coverage.json"))
            self.assertEqual(meta["files"][trace.name]["sha256"],hashlib.sha256(b"camera").hexdigest())
            self.assertNotIn(self.original.name,z.namelist())
        with self.assertRaises(ValueError):write_integration_archive(output,result)
        self.assertTrue(integration_archive_path(output).is_file())
    @patch("diagnostic_session.require_closed")
    @patch("diagnostic_session.guided")
    def test_campaign_two_modes_one_zip(self, run, closed):
        import zipfile
        from diagnostic_session import integration_campaign,campaign_paths
        output=self.bin/"campaign.json"
        def phase(folder,kit,p,frames,**kw):
            p.write_text("{}")
            return {"cleanup":"complete","log_inventory_final":True,"report_exists":True,
                    "analysis":{"camera_inventory":{"samples":[]}}}
        run.side_effect=phase
        result=integration_campaign(self.bin,self.kit,output,10,ask=lambda _: "y")
        self.assertTrue(result["complete"])
        self.assertFalse(result["aa_modes_verified"])
        self.assertEqual([c.kwargs["phase"] for c in run.call_args_list],["Off","TXAA"])
        with zipfile.ZipFile(result["integration_bundle"]["archive"]) as z:
            expected={k+"/"+p.name for k,_,p in campaign_paths(output)}
            self.assertEqual(set(z.namelist()),expected|{"integration-coverage.json"})
            meta=json.loads(z.read("integration-coverage.json"))
            self.assertFalse(meta["activation_allowed"])
            self.assertEqual(meta["publication_comparison"]["matched_extent_and_producer"],[])
            self.assertEqual(len(meta["files"]),2)
            self.assertTrue(all(r["engine_caller_provenance"]["status"]=="guard_or_startup_missing" for r in meta["phases"]))
    @patch("diagnostic_session.require_closed")
    @patch("diagnostic_session.guided")
    def test_campaign_stops_on_incomplete_cleanup(self, run, closed):
        from diagnostic_session import integration_campaign
        run.return_value={"cleanup":"partial","retained":["d3d11.dll"],"report_exists":True}
        result=integration_campaign(self.bin,self.kit,self.bin/"partial.json",10,ask=lambda _: "y")
        run.assert_called_once()
        self.assertFalse(result["complete"])
        self.assertEqual(result["retained"],["d3d11.dll"])
        self.assertEqual(result["phases"][0]["status"],"incomplete")
    @patch("diagnostic_session.require_closed")
    @patch("diagnostic_session.guided")
    def test_campaign_exception_does_not_inherit_prior_cleanup(self, run, closed):
        from diagnostic_session import integration_campaign
        run.side_effect=[{"cleanup":"complete","log_inventory_final":True,"report_exists":True,
                          "analysis":{"camera_inventory":{"samples":[]}}},ValueError("launch failed")]
        result=integration_campaign(self.bin,self.kit,self.bin/"failed.json",10,ask=lambda _: "y")
        self.assertFalse(result["complete"])
        self.assertEqual(result["cleanup"],"unknown")
        self.assertEqual(result["phases"][1]["status"],"failed")
    @patch("diagnostic_session.require_closed")
    @patch("diagnostic_session.guided")
    def test_campaign_rejects_existing_second_phase_before_launch(self, run, closed):
        from diagnostic_session import integration_campaign,campaign_paths
        output=self.bin/"collision.json"
        campaign_paths(output)[1][2].write_text("existing")
        with self.assertRaises(ValueError):integration_campaign(self.bin,self.kit,output,10)
        run.assert_not_called()
    @patch("diagnostic_session.engine_linkage")
    def test_campaign_caller_provenance(self, linkage):
        from diagnostic_session import campaign_caller_provenance
        output=self.bin/"caller.json"
        guard=output.with_name(output.name+".guard.log")
        startup=output.with_name(output.name+".startup.csv")
        guard.write_text("game_build_verified pid=42 tid=12 value=0x00000000 created=0x0000000000001234\n")
        startup.write_text("seq,event,pid,tid,chain_id,flags,caller_module,return_rva\n"
                           "1,publication_present,42,12,3,0,fc64,4096\n")
        row={"seq":1,"event":"publication_present","pid":42,"tid":12,"chain_id":3,
             "flags":0,"module":"fc64","return_rva":4096}
        ranges=[{"begin_rva":4000,"end_rva":4200}]
        linkage.return_value={"hashes":{"fc64.dll":"a"*64},"caller_locations":[
            {"module":"fc64","return_rva":4096,"executable":True,"runtime_functions":ranges,"events":[row]}]}
        link={"startup_present_seq":1,"chain_id":3,"caller_module":"fc64","return_rva":4096,"segment":1}
        a={"pass_trace":{"publication_present_links":{"status":"consistent_selected_chain_binding","links":[link]}}}
        result=campaign_caller_provenance(self.bin,output,a)
        self.assertEqual(result["status"],"exact_disk_metadata_available")
        self.assertTrue(result["publication_caller_joins"][0]["unique_executable_range_candidate"])
        self.assertFalse(result["primary_chain_verified"])
        self.assertFalse(result["activation_allowed"])
        self.assertFalse(result["process_lifetime_verified"])
        linkage.assert_called_once_with(self.bin,startup)
        self.assertEqual(result["live_caller_ranges"],[])
        startup.write_text(startup.read_text().replace("return_rva\n","return_rva,live_begin_rva,live_end_rva\n").replace("fc64,4096\n","fc64,4096,4000,4200\n"))
        row["live_runtime_function"]={"begin_rva":4000,"end_rva":4200}
        result=campaign_caller_provenance(self.bin,output,a)
        self.assertTrue(result["publication_caller_joins"][0]["live_disk_range_agreement"])
        self.assertEqual(result["live_caller_ranges"][0]["begin_rva"],4000)
        link["chain_id"]=2
        self.assertEqual(campaign_caller_provenance(self.bin,output,a)["publication_caller_joins"],[])
        linkage.reset_mock()
        guard.write_text(guard.read_text().replace("pid=42","pid=43"))
        self.assertEqual(campaign_caller_provenance(self.bin,output,a)["status"],"guard_startup_pid_mismatch_or_empty")
        linkage.assert_not_called()
        guard.write_text(guard.read_text().replace("pid=43","pid=42"))
        linkage.side_effect=ValueError("SHA mismatch")
        result=campaign_caller_provenance(self.bin,output,a)
        self.assertEqual(result["status"],"unavailable_or_invalid")
        self.assertFalse(result["activation_allowed"])
    def test_publication_coverage_requires_connected_backbuffer(self):
        from diagnostic_session import integration_coverage
        a={"analysis":{"pass_trace":{"publication_binding_paths":{"consumers":[],"backbuffer":[]}}}}
        self.assertFalse(integration_coverage(a)["checks"]["publication_binding_path"])
        a["analysis"]["pass_trace"]["publication_binding_paths"]["backbuffer"]=[{"producer_connected":True,"paths":[{}]}]
        self.assertTrue(integration_coverage(a)["checks"]["publication_binding_path"])

    def test_cross_mode_publication_comparison(self):
        import copy
        from diagnostic_session import compare_campaign_publication
        p={"segment":1,"ordinal":10,"sha256":"a"*64,"outputs":[[0,5,3840,2160,2,87],[1,6,3840,2160,2,61]],
           "raster":{"vertex_sha256":"b"*64,"viewport0_default_candidate":True}}
        b={"segment":1,"ordinal":11,"sha256":"c"*64,"rtv_mask":1,"inputs":[p["outputs"][0][:]]}
        link={"segment":1,"producer_ordinal":10,"publication_ordinal":11,"source_samples":2,
              "publication_kind":"msaa_2x_resolve"}
        t={"identity_dropped":0,"publication_present_links":{"status":"consistent_selected_chain_binding","links":[link]},
           "producer_raster_states":[p],"backbuffer_draws":[b]}
        a={"pass_trace":t}
        other=copy.deepcopy(a)
        q=other["pass_trace"]
        q["producer_raster_states"][0]["outputs"][0][1]=99
        q["backbuffer_draws"][0]["inputs"][0][1]=99
        result=compare_campaign_publication(a,other)
        self.assertTrue(result["matched_extent_and_producer"][0]["same_primary_samples"])
        self.assertFalse(result["activation_allowed"])
        self.assertFalse(result["primary_chain_verified"])
        q["producer_raster_states"][0]["outputs"][0][4]=1
        q["backbuffer_draws"][0]["inputs"][0][4]=1
        q["publication_present_links"]["links"][0]["source_samples"]=1
        self.assertFalse(compare_campaign_publication(a,other)["matched_extent_and_producer"][0]["same_primary_samples"])
        q["backbuffer_draws"][0]["inputs"][0][1]=98
        self.assertEqual(compare_campaign_publication(a,other)["txaa"],[])
        self.assertEqual(compare_campaign_publication({},a)["matched_extent_and_producer"],[])
        t["identity_dropped"]=1
        self.assertEqual(compare_campaign_publication(a,a)["off"],[])

    def test_cross_mode_camera_comparison(self):
        import copy
        from diagnostic_session import compare_campaign_temporal
        sha="a"*64
        row={"sha256":sha,"state":3,"layout_kind":1,"slot":0,"offset":480,"storage":3,
             "command_ordinal":4,"interval":1,"viewport":[0,0,160,90,0,1],
             "viewport_count":1,"viewport_selection":0,"depth_descriptor":[160,90,19,1],
             "inverse_consistent_candidate":True,"full_camera_fields":{"_CameraDirection_FOVDeg":{"values":[0,0,1,90]}},
             "projection_candidates":[{"orientation":"row_vector","view_z_sign_candidate":1,
                "viewport_aspect_matches":True,"projection_coefficients":[1,16/9,-.001,.1],
                "rotation_projection_offset_pair":{"current_minus_previous_pixels":[.1,0]}}]}
        a={"camera_inventory":{"samples":[row]},"position_dependencies":{"samples":[
            {"sha256":sha,"command_ordinal":4,"available":True,"matrix_dependency_candidates":{"_ViewRotProjectionMatrix":[44,45,46,47]}}]},
            "txaa_usage":{"draw_modes":[],"budget_exhausted":False,"registry_dropped":0}}
        b=copy.deepcopy(a)
        b["txaa_usage"]["draw_modes"]=[4]
        p=b["camera_inventory"]["samples"][0]["projection_candidates"][0]
        p["rotation_projection_offset_pair"]["current_minus_previous_pixels"]=[.5,-.25]
        result=compare_campaign_temporal(a,b)
        self.assertEqual(result["txaa_only_draw_modes"],[4])
        join=result["matched_layouts"][0]
        self.assertTrue(join["relative_shift_comparison_eligible"])
        self.assertTrue(join["off"]["samples"][0]["horizontal_field_agreement"])
        self.assertEqual(join["txaa"]["max_relative_center_pixels"],.5)
        self.assertFalse(result["aa_modes_verified"])
        self.assertFalse(result["effective_fov_verified"])
        p["projection_coefficients"][0]=1.1
        self.assertFalse(compare_campaign_temporal(a,b)["matched_layouts"][0]["relative_shift_comparison_eligible"])
        b["position_dependencies"]["samples"][0]["available"]=False
        self.assertEqual(compare_campaign_temporal(a,b)["matched_layouts"],[])
        self.assertEqual(compare_campaign_temporal({},b)["matched_layouts"],[])
    def test_guard_crash_identity(self):
        from diagnostic_session import guard_identity
        p=self.bin/"capture.guard.log"
        p.write_text("game_build_verified pid=42 tid=12 value=0x00000000\n")
        self.assertIsNone(guard_identity(p))
        p.write_text("game_build_verified pid=42 tid=12 value=0x00000000 created=0x0000000000001234\n")
        self.assertEqual(guard_identity(p),(42,0x1234))
        p.write_text(p.read_text().replace("game_build_verified","game_build_dll_rejected"))
        self.assertIsNone(guard_identity(p))
    def test_application_error_exact_process_lifetime(self):
        from diagnostic_session import match_application_error
        exe=r"C:\Game\Far Cry 4\bin\FarCry4.exe"
        event=f"""<Event xmlns="http://schemas.microsoft.com/win/2004/08/events/event">
        <System><Provider Name="Application Error"/><EventID>1000</EventID><Level>2</Level><EventRecordID>123</EventRecordID></System>
        <EventData><Data Name="AppName">FarCry4.exe</Data><Data Name="AppPath">{exe}</Data>
        <Data Name="ProcessId">0x2a</Data><Data Name="ProcessCreationTime">0x1234</Data>
        <Data Name="ExceptionCode">c0000005</Data></EventData></Event>"""
        def match(s,identity=(42,0x1234),path=exe):
            return match_application_error(("<Events>"+s+"</Events>").encode(),identity,path)
        self.assertEqual(match(event),{"event_id":1000,"event_record_id":123,"exception_code":"0xc0000005"})
        self.assertIsNone(match(event,(42,0x1235)))
        self.assertIsNone(match(event,(43,0x1234)))
        self.assertIsNone(match(event,path=r"D:\Other\FarCry4.exe"))
        self.assertIsNone(match(event.replace("Application Error","Windows Error Reporting")))
        self.assertIsNone(match(event.replace("<Level>2</Level>","<Level>4</Level>")))
        self.assertIsNone(match(event+event))
        self.assertIsNone(match(""))
        xml='<?xml version="1.0" encoding="UTF-16"?>'+ "<Events>"+event+"</Events>"
        self.assertEqual(match_application_error(xml.encode("utf-16"),(42,0x1234),exe),match(event))
        self.assertIsNone(match_application_error(b"",(42,0x1234),exe))
    @unittest.skipUnless(os.name=="nt","real Windows event query only")
    def test_read_only_windows_event_query(self):
        from diagnostic_session import query_application_errors
        raw=query_application_errors()
        self.assertIsInstance(raw,bytes)
        if raw:
            self.assertEqual(ET.fromstring(raw).tag,"Events")

    @patch("diagnostic_session.collect_crash_evidence")
    def test_guard_crash_does_not_classify_game_exit(self, collect):
        from diagnostic_session import write_startup_summary
        collect.return_value={"status":"matched_application_error","scope":"guarded_process_only",
                              "event_id":1000,"startup_failure_count_allowed":False}
        result={"cleanup":"complete","log_inventory_final":True,"process_exit":0}
        summary=write_startup_summary(self.bin,self.bin/"crash.json",result)
        self.assertTrue(summary["guarded_process_crash_confirmed"])
        self.assertFalse(summary["actual_game_exit_classified"])
        self.assertFalse(summary["crash_evidence"]["startup_failure_count_allowed"])
        collect.assert_called_once()
        collect.reset_mock()
        summary=write_startup_summary(self.bin,self.bin/"incomplete.json",
                                      dict(result,cleanup="partial"))
        self.assertFalse(summary["guarded_process_crash_confirmed"])
        collect.assert_not_called()

    def test_startup_identity_environment(self):
        env={"FC4_ENHANCED_STARTUP_IDENTITY":"1","FC4_ENHANCED_FPS":"2","FC4_ENHANCED_DISCOVERY_TRACE":"1"}
        self.assertNotIn("FC4_ENHANCED_STARTUP_IDENTITY",focused_environment(env.copy()))
        self.assertEqual(focused_environment(env.copy(),startup_identity=True),{"FC4_ENHANCED_STARTUP_IDENTITY":"1"})
        with self.assertRaises(ValueError):focused_environment({},startup_identity=True,publication_trace=True)
    def test_txaa_provenance_environment(self):
        key="FC4_ENHANCED_TXAA_PROVENANCE"
        self.assertNotIn(key,focused_environment({key:"1"}))
        self.assertEqual(focused_environment({},startup_identity=True,txaa_provenance=True),{key:"1","FC4_ENHANCED_STARTUP_IDENTITY":"1"})
        with self.assertRaises(ValueError):focused_environment({},txaa_provenance=True)
    def test_focused_environment(self):
        original={"FC4_ENHANCED_FOCUSED_CAMERA":"1","FC4_ENHANCED_DENSE_SURFACE":"1","PATH":"safe"}
        self.assertEqual(focused_environment(original.copy()),{"PATH":"safe"})
        self.assertEqual(focused_environment(original.copy(),focused_camera=True),
                         {"PATH":"safe","FC4_ENHANCED_FOCUSED_CAMERA":"1"})
        self.assertEqual(focused_environment({"PATH":"safe"},focused_camera=True,dense_surface=True),original)
        with self.assertRaises(ValueError):focused_environment({},dense_surface=True)
    def test_spatial_preview_environment_explicit(self):
        key="FC4_ENHANCED_SPATIAL_PREVIEW"
        original={key:"1","PATH":"safe"}
        self.assertEqual(focused_environment(original.copy()),{"PATH":"safe"})
        self.assertEqual(focused_environment(original.copy(),focused_camera=True),
                         {"PATH":"safe","FC4_ENHANCED_FOCUSED_CAMERA":"1"})
        self.assertEqual(focused_environment({"PATH":"safe"},focused_camera=True,spatial_preview=True),
                         {"PATH":"safe","FC4_ENHANCED_FOCUSED_CAMERA":"1",key:"1"})
        with self.assertRaisesRegex(ValueError,"requires focused"):focused_environment({},spatial_preview=True)
        self.assertEqual(original,{key:"1","PATH":"safe"})
    def test_native_temporal_environment(self):
        key="FC4_ENHANCED_NATIVE_TEMPORAL_SAMPLES"
        self.assertNotIn(key,focused_environment({key:"1"},publication_trace=True))
        self.assertEqual(focused_environment({},publication_trace=True,native_temporal_samples=True),
                         {key:"1","FC4_ENHANCED_PUBLICATION_TRACE":"1","FC4_ENHANCED_STARTUP_IDENTITY":"1"})
        with self.assertRaises(ValueError):focused_environment({},native_temporal_samples=True)
        with self.assertRaises(ValueError):focused_environment({},publication_trace=True,native_temporal_samples=True,focused_camera=True)
    def test_publication_environment_explicit(self):
        key="FC4_ENHANCED_PUBLICATION_TRACE"
        stale={key:"1","FC4_ENHANCED_SPATIAL_PREVIEW":"1","FC4_ENHANCED_DISCOVERY_TRACE":"1"}
        self.assertEqual(focused_environment(stale.copy()),{"FC4_ENHANCED_DISCOVERY_TRACE":"1"})
        self.assertEqual(focused_environment(stale.copy(),publication_trace=True),{key:"1","FC4_ENHANCED_STARTUP_IDENTITY":"1"})
        with self.assertRaises(ValueError):focused_environment({},publication_trace=True,focused_camera=True)
    @patch("diagnostic_session.require_closed")
    @patch("diagnostic_session.uninstall")
    @patch("diagnostic_session.start_game")
    @patch("diagnostic_session.install")
    def test_guided_publication(self, setup, start, remove, closed):
        start.return_value.wait.return_value=0
        remove.return_value={"removed":list(NAMES),"retained":[]}
        answers=iter(["y","q","y"])
        output=self.bin/"publication.json"
        result=guided(self.bin,self.kit,output,10,ask=lambda _:next(answers),publication_trace=True)
        start.assert_called_once_with(self.bin,output,10,True,True,publication_trace=True)
        self.assertEqual(result["cleanup"],"complete")
        summary=json.loads(Path(result["session_summary"]).read_text(encoding="utf-8"))
        self.assertEqual(summary["observation_mode"],"publication_trace")
        self.assertTrue(summary["temporary_files_absent"])
        self.assertTrue(summary["log_inventory_final"])
        self.assertFalse(summary["actual_game_exit_classified"])
        self.assertFalse(summary["activation_allowed"])
        self.assertFalse(summary["report_exists"])
        self.assertEqual(summary["cleanup"],"complete")
    @patch("diagnostic_session.require_closed")
    @patch("diagnostic_session.uninstall")
    @patch("diagnostic_session.start_game")
    @patch("diagnostic_session.install")
    def test_guided_publication_retained_file(self, setup, start, remove, closed):
        start.return_value.wait.return_value=0
        (self.bin/NAMES[0]).write_bytes(b"retained")
        remove.return_value={"removed":[],"retained":[]}
        answers=iter(["y","q","y"])
        result=guided(self.bin,self.kit,self.bin/"retained.json",10,ask=lambda _:next(answers),publication_trace=True)
        summary=json.loads(Path(result["session_summary"]).read_text(encoding="utf-8"))
        self.assertEqual(summary["cleanup"],"partial")
        self.assertEqual(result["cleanup"],"partial")
        self.assertEqual(result["retained"],[NAMES[0]])
        self.assertFalse(summary["temporary_files_absent"])
        self.assertTrue((self.bin/NAMES[0]).exists())
        self.assertNotIn("crash_evidence",summary)
    @patch("diagnostic_session.require_closed")
    @patch("diagnostic_session.uninstall")
    @patch("diagnostic_session.start_game")
    @patch("diagnostic_session.install")
    def test_guided_startup_logs_after_launcher_exit(self, setup, start, remove, closed):
        start.return_value.wait.return_value=0
        remove.return_value={"removed":list(NAMES),"retained":[]}
        output=self.bin/"startup.json"
        late=[output.with_name(output.name+s) for s in (".guard.log",".bridge.log",".hooks.log",".startup.csv",".txaa-stack.csv",".txaa-coverage.csv")]
        answers=iter(["y","y"])
        def ask(prompt):
            answer=next(answers)
            if prompt.startswith("Close ALL"):
                # Model the real game having run after the initial process exit.
                for p in late:p.write_text("late fixture",encoding="utf-8")
            return answer
        result=guided(self.bin,self.kit,output,10,ask=ask,startup_identity=True)
        start.assert_called_once_with(self.bin,output,10,False,True,startup_identity=True)
        self.assertEqual(result["startup_logs"],list(map(str,late)))
        self.assertTrue(result["log_inventory_final"])
        summary=json.loads((output.with_name(output.name+".session-summary.json")).read_text())
        self.assertTrue(summary["temporary_files_absent"])
        self.assertTrue(summary["log_inventory_final"])
        self.assertFalse(summary["actual_game_exit_classified"])
        self.assertEqual(summary["cleanup"],"complete")
        self.assertFalse(result["report_exists"])
        self.assertFalse(marker_for(output).exists())
        self.assertEqual(result["cleanup"],"complete")
    @patch("diagnostic_session.require_closed")
    @patch("diagnostic_session.uninstall")
    @patch("diagnostic_session.start_game")
    @patch("diagnostic_session.install")
    def test_txaa_marker_is_separate(self, setup, start, remove, closed):
        start.return_value.wait.return_value=0
        remove.return_value={"removed":list(NAMES),"retained":[]}
        output=self.bin/"txaa.json"
        answers=iter(["y","","y"])
        result=guided(self.bin,self.kit,output,10,ask=lambda _:next(answers),startup_identity=True,txaa_provenance=True)
        self.assertTrue(txaa_marker_for(output).is_file())
        self.assertFalse(marker_for(output).exists())
        self.assertTrue(result["txaa_marker_requested"])
        summary=json.loads((output.with_name(output.name+".session-summary.json")).read_text())
        self.assertTrue(summary["txaa_marker_requested"])
        self.assertFalse(summary["activation_allowed"])
        start.assert_called_once_with(self.bin,output,10,False,True,startup_identity=True,txaa_provenance=True)
    def test_fps_modes(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)/'Enhanced.cfg'
            for mode in ('off','on','fps','fps_latency'):
                p.write_text('fps_overlay='+mode,encoding='utf-8')
                self.assertEqual(read_fps_mode(p),mode)
                self.assertEqual(read_fps_setting(p),mode!='off')
    def test_fps_config(self):
        p=self.kit/'Enhanced.cfg'
        for data,enabled in [('upscaler=quality_k\nreflex=on_boost',False),('fps_overlay=on\nupscaler=quality_k',True),('fps_overlay=off',False)]:
            p.write_text(data,encoding='utf-8');self.assertEqual(read_fps_setting(p),enabled)
        for data in ('fps_overlay=yes','fps_overlay=on\nfps_overlay=off','fps_overlay','x'*16385):
            p.write_text(data,encoding='utf-8')
            with self.assertRaises(ValueError):read_fps_setting(p)
    def test_roundtrip(self):
        self.install()
        self.assertEqual(len(uninstall(self.bin)["removed"]),3)
        self.assertEqual(list(self.bin.iterdir()),[self.original])
        self.assertEqual(self.original.read_bytes(),b"original")
    def test_conflict(self):
        p=self.bin/"D3D11.DLL"; p.write_bytes(b"existing")
        with self.assertRaises(ValueError): self.install()
        self.assertEqual(p.read_bytes(),b"existing")
        self.assertFalse((self.bin/RECEIPT).exists())
    def test_changed(self):
        self.install()
        p=self.bin/NAMES[0]; p.write_bytes(b"changed")
        self.assertEqual(uninstall(self.bin)["retained"],[NAMES[0]])
        self.assertEqual(p.read_bytes(),b"changed")
        self.assertTrue((self.bin/RECEIPT).exists())
    def test_manifest(self):
        (self.kit/NAMES[0]).write_bytes(b"bad")
        with self.assertRaises(ValueError): self.install()
        self.assertFalse((self.bin/RECEIPT).exists())
    def test_invalid_metadata(self):
        p=self.kit/"manifest.json"
        original=p.read_text()
        for raw in ("[]","null","{}",original.replace('"schema": 1','"schema": true'),
                    original.replace('"schema": 1','"schema": 1, "schema": 1'),
                    " "*4097+original):
            p.write_text(raw)
            with self.assertRaises(ValueError):self.install()
            self.assertFalse((self.bin/RECEIPT).exists())
        p.write_text(original)
        self.install()
        receipt=self.bin/RECEIPT
        receipt.write_text("[]")
        with self.assertRaises(ValueError):uninstall(self.bin)
        self.assertTrue(all((self.bin/n).exists() for n in NAMES))

    def test_linked_package_and_installed_files(self):
        source=self.kit/NAMES[0]
        alias=self.kit/"alias"
        try:os.link(source,alias)
        except OSError:self.skipTest("hardlinks unavailable")
        with self.assertRaises(ValueError):self.install()
        self.assertFalse((self.bin/RECEIPT).exists())
        alias.unlink()
        self.install()
        installed=self.bin/NAMES[0]
        os.link(installed,alias)
        self.assertEqual(uninstall(self.bin)["retained"],[NAMES[0]])
        self.assertTrue(installed.exists())
        self.assertEqual(alias.read_bytes(),source.read_bytes())

    def test_second_read_is_bounded_and_rollback_preserves_changed_file(self):
        from diagnostic_session import read_regular
        from unittest.mock import patch
        original=read_regular
        calls=[]
        def change(path,limit):
            if path.name==NAMES[1] and path.parent==self.kit:
                calls.append(path)
                if len(calls)==2:
                    (self.bin/NAMES[0]).unlink()
                    raise ValueError("package changed")
            return original(path,limit)
        with patch("diagnostic_session.read_regular",side_effect=change):
            with self.assertRaisesRegex(ValueError,"package changed"):self.install()
        self.assertTrue((self.bin/RECEIPT).exists())
        self.assertEqual(uninstall(self.bin)["retained"],[])

    def test_trigger(self):
        output=self.bin/"capture.json"
        trigger(output)
        self.assertTrue(marker_for(output).is_file())
        self.assertFalse(output.exists())
        with self.assertRaises(FileExistsError): trigger(output)
    def test_trigger_existing_report(self):
        output=self.bin/"capture.json";output.write_text("existing")
        with self.assertRaises(ValueError): trigger(output)
        self.assertFalse(marker_for(output).exists())
    @patch("diagnostic_session.require_closed")
    @patch("diagnostic_session.install")
    def test_guided_cancel(self, setup, closed):
        result=guided(self.bin,self.kit,self.bin/"out.json",10,ask=lambda _: "n")
        self.assertTrue(result["cancelled"])
        setup.assert_not_called()
    @patch("diagnostic_session.require_closed")
    @patch("diagnostic_session.uninstall")
    @patch("diagnostic_session.start_game")
    @patch("diagnostic_session.install")
    def test_guided_roundtrip(self, setup, start, remove, closed):
        start.return_value=Mock()
        start.return_value.wait.return_value=0
        remove.return_value={"removed":list(NAMES),"retained":[]}
        answers=iter(["y","","y"])
        output=self.bin/"out.json"
        result=guided(self.bin,self.kit,output,10,ask=lambda _:next(answers))
        self.assertEqual(result["cleanup"],"complete")
        self.assertTrue(marker_for(output).is_file())
        start.assert_called_once_with(self.bin,output,10,True,True)
        self.assertEqual(closed.call_count,3)
        remove.assert_called_once_with(self.bin)
    @patch("diagnostic_session.require_closed")
    @patch("diagnostic_session.uninstall")
    @patch("diagnostic_session.start_game")
    @patch("diagnostic_session.install")
    def test_guided_no_cleanup_without_consent(self, setup, start, remove, closed):
        start.return_value.wait.return_value=0
        answers=iter(["y","q","n"])
        result=guided(self.bin,self.kit,self.bin/"out.json",10,ask=lambda _:next(answers))
        self.assertEqual(result["cleanup"],"not_attempted")
        self.assertFalse(result["log_inventory_final"])
        remove.assert_not_called()
    @patch("diagnostic_session.time.sleep")
    @patch("diagnostic_session.require_closed")
    @patch("diagnostic_session.uninstall")
    @patch("diagnostic_session.start_game")
    @patch("diagnostic_session.install")
    def test_guided_delayed_marker(self, setup, start, remove, closed, sleep):
        start.return_value.wait.return_value=0
        remove.return_value={"removed":list(NAMES),"retained":[]}
        output=self.bin/"out.json"
        def before_marker(seconds):
            self.assertEqual(seconds,5)
            self.assertFalse(marker_for(output).exists())
        sleep.side_effect=before_marker
        answers=iter(["y","","y"])
        result=guided(self.bin,self.kit,output,120,ask=lambda _:next(answers),
                      publication_trace=True,native_temporal_samples=True,delay=5)
        sleep.assert_called_once_with(5)
        self.assertTrue(marker_for(output).is_file())
        self.assertEqual(result["trigger_delay_seconds"],5)
        summary=json.loads(Path(result["session_summary"]).read_text())
        self.assertEqual(summary["trigger_delay_seconds"],5)
        self.assertTrue(summary["frame_marker_requested"])
        self.assertEqual(result["cleanup"],"complete")
    @patch("diagnostic_session.require_closed")
    def test_guided_delay_invalid_before_install(self, closed):
        for delay in (-1,61,True,1.5):
            with self.assertRaises(ValueError):
                guided(self.bin,self.kit,self.bin/"out.json",120,delay=delay)
        with self.assertRaises(ValueError):
            guided(self.bin,self.kit,self.bin/"out.json",120,startup_identity=True,delay=5)
        closed.assert_not_called()
    @patch("diagnostic_session.subprocess.run")
    def test_require_closed_valid_inventory(self, run):
        run.return_value=subprocess.CompletedProcess([],0,
            '"System Idle Process","0","Services","0","8 K"\n"explorer.exe","123","Console","1","100 K"\n',"")
        require_closed()
        self.assertEqual(run.call_args.kwargs["timeout"],20)
        for name in ("FarCry4.EXE","farcry4_d3d11.exe","ige_wpf64.exe"):
            run.return_value.stdout=f'"{name}","124","Console","1","100 K"\n'
            with self.subTest(name=name),self.assertRaisesRegex(ValueError,"close Far Cry 4"):
                require_closed()

    @patch("diagnostic_session.subprocess.run")
    def test_require_closed_rejects_unreliable_inventory(self, run):
        for stdout,stderr in (("", ""),("INFO: no tasks",""),
                             ('"unterminated',""),('"explorer.exe","123"',""),
                             ('"explorer.exe","?","Console","1","100 K"',""),
                             ('"explorer.exe","123","Console","1","100 K"',"error")):
            run.return_value=subprocess.CompletedProcess([],0,stdout,stderr)
            with self.subTest(stdout=stdout,stderr=stderr),self.assertRaisesRegex(ValueError,"cannot verify"):
                require_closed()
        for exc in (OSError("missing tasklist"),subprocess.TimeoutExpired("tasklist",20),
                    subprocess.CalledProcessError(1,"tasklist")):
            run.side_effect=exc
            with self.assertRaisesRegex(ValueError,"cannot verify"):
                require_closed()

    @patch("diagnostic_session.require_closed")
    @patch("diagnostic_session.install")
    def test_guided_rechecks_after_consent(self, setup, closed):
        closed.side_effect=[None,ValueError("cannot verify")]
        with self.assertRaisesRegex(ValueError,"cannot verify"):
            guided(self.bin,self.kit,self.bin/"out.json",10,ask=lambda _: "y")
        setup.assert_not_called()

    def test_preflight(self):
        with self.assertRaises(ValueError): install(self.bin,self.kit,lambda _:{"static_checks_pass":False})
        self.assertFalse((self.bin/RECEIPT).exists())
if __name__=="__main__":
    unittest.main()
