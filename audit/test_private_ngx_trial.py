import tempfile
import json
import unittest
from pathlib import Path
from private_ngx_trial import NAMES, RECEIPT, MINHOOK_PIN, STREAMLINE_PIN, digest, load_build_receipt, install, uninstall, collect_trial_report, trial_env, run_group, CAMPAIGNS, sustained_viewport_publication, sustained_projection_publication, classify_application_errors, application_crash_check

from private_ngx_trial import summarize_trial_progress, PROTOTYPE_CHECKS

class PrivateTrialTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.folder = Path(self.tmp.name)/"game"
        self.payload = Path(self.tmp.name)/"build"
        self.folder.mkdir()
        self.payload.mkdir()
        for name in NAMES:
            (self.payload/name).write_bytes(name.encode())

    def check(self, folder):
        return {"static_checks_pass": True}

    def test_build_receipt(self):
        head = 'a'*40
        receipt = self.payload/'private-build-receipt.json'
        r = {'schema':1, 'scope':'private compilation only', 'source_commit':head,
             'minhook_commit':MINHOOK_PIN, 'streamline_headers_commit':STREAMLINE_PIN,
             'configuration':'Release x64','compiled':True,'game_verified':False,'deployable':False,
             'files':[{'name':n,'bytes':(self.payload/n).stat().st_size,'sha256':digest(self.payload/n)} for n in NAMES]}
        receipt.write_text(json.dumps(r),encoding='utf-8-sig')
        expected = load_build_receipt(self.payload,self.payload,head)
        self.assertEqual(set(expected),set(NAMES))
        with self.assertRaises(ValueError):load_build_receipt(self.payload,self.payload,head,permissive_diagnostic=True)
        r['permissive_diagnostic']=True
        for bad in (None, [], PROTOTYPE_CHECKS[:-1], PROTOTYPE_CHECKS[::-1], PROTOTYPE_CHECKS+['extra'], PROTOTYPE_CHECKS[:-1]+[PROTOTYPE_CHECKS[0]]):
            r['prototype_checks']=bad
            receipt.write_text(json.dumps(r),encoding='utf-8-sig')
            with self.assertRaises(ValueError):load_build_receipt(self.payload,self.payload,head,permissive_diagnostic=True)
        r['prototype_checks']=PROTOTYPE_CHECKS
        receipt.write_text(json.dumps(r),encoding='utf-8-sig')
        diagnostic=load_build_receipt(self.payload,self.payload,head,permissive_diagnostic=True)
        self.assertEqual(set(diagnostic),set(NAMES))
        with self.assertRaises(ValueError):load_build_receipt(self.payload,self.payload,head,permissive_diagnostic=False)
        r['permissive_diagnostic']=False
        receipt.write_text(json.dumps(r),encoding='utf-8-sig')
        with self.assertRaises(ValueError):load_build_receipt(self.payload,self.payload,head)
        r['prototype_checks']=[]
        receipt.write_text(json.dumps(r),encoding='utf-8-sig')
        with self.assertRaises(ValueError):load_build_receipt(self.payload,self.payload,'b'*40)
        (self.payload/NAMES[0]).write_bytes(b'changed')
        with self.assertRaises(ValueError):load_build_receipt(self.payload,self.payload,head)
        with self.assertRaises(ValueError):install(self.folder,self.payload,self.check,expected_hashes=expected)
        self.assertEqual(list(self.folder.iterdir()),[])
        (self.payload/NAMES[0]).write_bytes(NAMES[0].encode())
        r['files'][1]=r['files'][0]
        receipt.write_text(json.dumps(r),encoding='utf-8')
        with self.assertRaises(ValueError):load_build_receipt(self.payload,self.payload,head)

    def test_patch_audit_trace(self):
        from private_ngx_trial import parse_patch_audit
        def row(mode,mask,pid=1):
            return f"patch mode={mode} interval=1 ordinal=2 epoch=3 mask={mask} pid={pid} tid=2 value=0x00000000"
        valid="00000000,00000000,00000000,00000000,00000000,00ff0000,00300000,00000000"
        pre=row("preflight",valid)
        sub=row("submitted",valid)
        result=parse_patch_audit([pre,sub])
        self.assertEqual(result["status"],"cpu_upload_invariance_observed")
        self.assertEqual(result["samples"][0]["changed_word_indices"],list(range(176,184))+[212,213])
        self.assertEqual(result["samples"][1]["unchanged_word_count"],230)
        self.assertFalse(result["gpu_verified"])
        self.assertFalse(result["activation_allowed"])
        for bad in ([pre,pre],[pre,row("submitted",valid,3)],
                    [row("submitted",valid[:-8]+"00000001")],
                    [row("submitted",valid[:-8]+"80000000")],[pre[:-1]],[]):
            self.assertEqual(parse_patch_audit(bad)["status"],"incomplete_or_invalid")
        self.assertEqual(parse_patch_audit(None)["status"],"unavailable")

    def test_bounded_trial_report(self):
        (self.payload/'trial.ngx-trial.log').write_text('ready\n',encoding='ascii')
        (self.payload/'trial.ngx-progress.log').write_text('sample=8 present=60\npartial\nsample=2 present=3\n',encoding='ascii')
        (self.payload/'trial.ngx-host.log').write_bytes(b'x'*8193)
        (self.payload/'trial.ngx-eval.log').write_text('ngx_evaluate_succeeded\n',encoding='ascii')
        (self.payload/'trial.ngx-material.log').write_text('m_5_vs_'+'a'*64+'_ps_'+'b'*64+'\n',encoding='ascii')
        (self.payload/'trial.ngx-refusals.log').write_text('present=60 total=2 overflow=0\nvs='+'a'*64+' ps='+'b'*64+' class=2 depthOnly=0 material=0 materialReason=2 materialRefusal=input hr=0x00000001 stage=0 count=2\n',encoding='ascii')
        (self.payload/'trial.ngx-stall.log').write_text('stall_gate_ready_0_publication_0_depth_0_conflict_0_resize_0_fault_0\n',encoding='ascii')
        (self.payload/'secret-sdk-data.txt').write_text('not included')
        output = collect_trial_report(self.payload,'a'*40,{'removed':list(NAMES),'retained':[]})
        report = json.loads(output.read_text())
        self.assertEqual(report['logs']['trial.ngx-progress.log'],['sample=8 present=60','partial','sample=2 present=3'])
        self.assertFalse(sustained_viewport_publication(report))
        self.assertIn('trial.ngx-host.log',report['unavailable'])
        self.assertEqual(report['logs']['trial.ngx-eval.log'],['ngx_evaluate_succeeded'])
        self.assertEqual(report['logs']['trial.ngx-material.log'],['m_5_vs_'+'a'*64+'_ps_'+'b'*64])
        self.assertEqual(report['logs']['trial.ngx-refusals.log'][0],'present=60 total=2 overflow=0')
        self.assertIn('materialRefusal=input',report['logs']['trial.ngx-refusals.log'][1])
        self.assertEqual(report['logs']['trial.ngx-stall.log'],['stall_gate_ready_0_publication_0_depth_0_conflict_0_resize_0_fault_0'])
        self.assertNotIn('secret-sdk-data.txt',report['logs'])
        self.assertFalse(report['game_verified'])
        self.assertIsNone(report['process_exit_code'])
        with self.assertRaises(FileExistsError):collect_trial_report(self.payload,'a'*40,None)

    def test_camera_pair_report(self):
        from private_ngx_trial import parse_camera_pair,_CAMERA_PAIR_GROUPS,_WATER_VS,_WATER_PS
        labels=["pair interval=2 reference_ordinal=5 candidate_ordinal=9 upload=7 width=3840 height=2160",
                "reference_vs_"+"a"*64+"_ps_"+"b"*64,
                f"candidate_vs_{_WATER_VS}_ps_{_WATER_PS}"]
        for side in ("reference","candidate"):
            for offset,count in _CAMERA_PAIR_GROUPS.items():
                labels.append(f"{side}_{offset}"+"_80000000"*count)
        lines=[s+" pid=1 tid=2 value=0x00000000" for s in labels]
        parsed=parse_camera_pair(lines)
        self.assertEqual(parsed["status"],"captured")
        self.assertEqual(parsed["words"]["candidate"]["176"],["80000000"]*16)
        self.assertFalse(parsed["activation_allowed"])
        self.assertEqual(parse_camera_pair(None)["status"],"unavailable")
        for bad in (lines[:-1],lines+lines[:1],lines[:3]+[lines[3].replace("tid=2","tid=3")]+lines[4:],
                    [lines[0].replace("candidate_ordinal=9","candidate_ordinal=4")]+lines[1:],
                    lines[:3]+[lines[3].replace("80000000","xxxxxxxx",1)]+lines[4:]):
            self.assertEqual(parse_camera_pair(bad)["status"],"incomplete_or_invalid")
        (self.payload/"trial.ngx-camera-pair.log").write_text("\n".join(lines)+"\n",encoding="ascii")
        report=json.loads(collect_trial_report(self.payload,"a"*40,None).read_text())
        self.assertEqual(report["camera_pair"],parsed)
        self.assertFalse(report["game_verified"])

    def test_expanded_progress_ring_bound(self):
        # A fully allocated new ring is larger than the legacy 128 KiB cap.
        for record_bytes in (2048,3072):
            with self.subTest(record_bytes=record_bytes):
                session=self.payload/str(record_bytes);session.mkdir()
                data=b''.join((f'sample={i} present={i*60}'.encode().ljust(record_bytes-1,b' ')+b'\n') for i in range(64))
                (session/'trial.ngx-progress.log').write_bytes(data)
                report=json.loads(collect_trial_report(session,'a'*40,None).read_text())
                self.assertEqual(len(report['logs']['trial.ngx-progress.log']),64)
                self.assertEqual(report['logs']['trial.ngx-progress.log'][-1],'sample=63 present=3780')
        session=self.payload/'oversize';session.mkdir()
        (session/'trial.ngx-progress.log').write_bytes(b'x'*(64*3072+1))
        report=json.loads(collect_trial_report(session,'a'*40,None).read_text())
        self.assertIn('trial.ngx-progress.log',report['unavailable'])

    def test_collected_progress_preserves_failed_qualification(self):
        rows=self.publication_log()['trial.ngx-progress.log']
        valid=('\n'.join(reversed(rows))+'\n').encode('ascii')
        variants=(
            (valid,True),
            (valid.replace(b'\n',b'\r\n'),True),
            (valid+b'partial\n',False),
            (valid+b'\n',False),
            (valid[:-1],False),
            (valid+b'\xff\n',False),
            (valid+b'sample='+b'9'*5000+b' present=180\n',False),
        )
        for index,(data,expected) in enumerate(variants):
            session=self.payload/f'progress-{index}';session.mkdir()
            (session/'trial.ngx-progress.log').write_bytes(data)
            report=json.loads(collect_trial_report(session,'a'*40,None).read_text())
            self.assertIn('trial.ngx-progress.log',report['logs'])
            self.assertEqual(sustained_viewport_publication(report),expected)
            self.assertEqual(report['progress_summary']['present'],120)

    def test_patch_trace_framing_and_unreadable_camera_evidence(self):
        from private_ngx_trial import parse_patch_audit
        mask="00000000,00000000,00000000,00000000,00000000,00ff0000,00300000,00000000"
        line=f"patch mode=preflight interval=1 ordinal=2 epoch=3 mask={mask} pid=1 tid=2 value=0x00000000"
        for i,(data,expected) in enumerate(((line+"\n",True),(line,False),(line+"\n\n",False))):
            session=self.payload/f"patch-framing-{i}";session.mkdir()
            (session/"trial.ngx-patch-audit.log").write_bytes(data.encode("ascii"))
            (session/"trial.ngx-camera-pair.log").write_bytes(b"x"*8193)
            report=json.loads(collect_trial_report(session,"a"*40,None).read_text())
            self.assertEqual(parse_patch_audit(report["logs"]["trial.ngx-patch-audit.log"])["status"]=="cpu_upload_invariance_observed",expected)
            self.assertIn("trial.ngx-camera-pair.log",report["invalid_logs"])

    def test_progress_summary_is_observational(self):
        first="sample=8 present=60 preflight_ok=100 jitter_ok=0 material_reflect=7 material_link=3 bind_pixel=2"
        second="sample=9 present=120 preflight_ok=200 jitter_ok=0 material_reflect=20 material_link=5 bind_pixel=3"
        result=summarize_trial_progress([second,first])
        self.assertEqual(result["present"],120)
        self.assertEqual(result["recent_60_present_delta"]["material_reflect"],13)
        self.assertEqual(result["material_candidate_refusals"],{"material_reflect":20,"material_link":5})
        self.assertEqual(result["unobserved_stages"],["jitter_ok"])
        self.assertNotIn("compose_ok",result["observed_stage_counts"])
        self.assertNotIn("recent_60_present_delta",summarize_trial_progress([first,second.replace("sample=9","sample=10")]))
        self.assertNotIn("recent_60_present_delta",summarize_trial_progress([first,second.replace("material_reflect=20","material_reflect=1")]))
        self.assertEqual(summarize_trial_progress([first,first])["status"],"ambiguous_duplicate_sample")
        self.assertEqual(summarize_trial_progress(["sample=1 present=1 present=2"])["status"],"unavailable")
        self.assertEqual(summarize_trial_progress(["sample=1 present=18446744073709551616"])["status"],"unavailable")
        self.assertEqual(summarize_trial_progress(None)["status"],"unavailable")

    def test_evaluation_only_environment(self):
        from unittest.mock import patch
        with patch.dict('os.environ', {'FC4_ENHANCED_NGX_EVALUATION_ONLY':'1'}):
            self.assertNotIn('FC4_ENHANCED_NGX_EVALUATION_ONLY',trial_env('r','d','g','t'))
            self.assertEqual(trial_env('r','d','g','t',True)['FC4_ENHANCED_NGX_EVALUATION_ONLY'],'1')
        with patch.dict('os.environ', {'FC4_ENHANCED_NGX_VIEWPORT_TRIAL':'1'}):
            self.assertNotIn('FC4_ENHANCED_NGX_VIEWPORT_TRIAL',trial_env('r','d','g','t'))
            self.assertEqual(trial_env('r','d','g','t',False,True)['FC4_ENHANCED_NGX_VIEWPORT_TRIAL'],'1')
            with self.assertRaises(ValueError):trial_env('r','d','g','t',True,True)

    @staticmethod
    def publication_log():
        return {"trial.ngx-progress.log": [
            "sample=8 present=60 present_join=20 compose_ok=20 jitter_ok=100 geometry_rejected=2 history_discard=0",
            "sample=9 present=120 present_join=80 compose_ok=80 jitter_ok=400 geometry_rejected=2 history_discard=0"]}

    def test_sustained_publication_gate(self):
        self.assertTrue(sustained_viewport_publication({"logs":self.publication_log()}))
        self.assertFalse(sustained_viewport_publication({"logs":{}}))
        for old, new in (("present_join=80","present_join=79"),
                         ("compose_ok=80","compose_ok=79"),
                         ("jitter_ok=400","jitter_ok=100"),
                         ("geometry_rejected=2","geometry_rejected=3"),
                         ("history_discard=0","history_discard=1"),
                         ("sample=9","sample=10"),
                         ("present=120","present=121")):
            modified = self.publication_log()
            modified["trial.ngx-progress.log"][1] = modified["trial.ngx-progress.log"][1].replace(old,new)
            self.assertFalse(sustained_viewport_publication({"logs":modified}))

    def test_publication_requires_latest_clean_window_and_valid_ring(self):
        logs=self.publication_log()
        rows=logs["trial.ngx-progress.log"]
        failed="sample=10 present=180 present_join=139 compose_ok=140 jitter_ok=700 geometry_rejected=3 history_discard=1"
        self.assertFalse(sustained_viewport_publication({"logs":{"trial.ngx-progress.log":rows+[failed]}}))
        recovered="sample=11 present=240 present_join=199 compose_ok=200 jitter_ok=1000 geometry_rejected=3 history_discard=1"
        self.assertTrue(sustained_viewport_publication({"logs":{"trial.ngx-progress.log":rows+[failed,recovered]}}))
        for invalid in ("truncated",rows[-1],rows[-1].replace("sample=9","sample=10"),
                        failed.replace("geometry_rejected=3","geometry_rejected=0"),
                        failed.replace("present=180","present=18446744073709551616")):
            self.assertFalse(sustained_viewport_publication({"logs":{"trial.ngx-progress.log":rows+[invalid]}}))

    def test_application_crash_event_classification(self):
        def event(name):
            return ('<Event xmlns="http://schemas.microsoft.com/win/2004/08/events/event">'
                    '<EventData><Data Name="AppName">'+name+'</Data></EventData></Event>')
        self.assertEqual(classify_application_errors('<Events/>')['status'],'no_matching_event')
        self.assertEqual(classify_application_errors('<Events>'+event('Other.exe')+'</Events>')['status'],'no_matching_event')
        result = classify_application_errors('<Events>'+event('FarCry4.EXE')+event('Other.exe')+'</Events>')
        self.assertEqual(result,{'status':'game_crash_event','matching_events':1})
        for bad in ('', '<Events><Event/></Events>', '<Other/>', '<Events>'+event('')+'</Events>',
                    '<Events>'+event('other.exe')*257+'</Events>'):
            self.assertEqual(classify_application_errors(bad)['status'],'unavailable')
        self.assertEqual(application_crash_check(None,None)['status'],'unavailable')

    def test_crash_details_are_bounded_and_path_free(self):
        prefix = '<Event xmlns="http://schemas.microsoft.com/win/2004/08/events/event"><EventData>'
        suffix = '</EventData></Event>'
        event = prefix + '<Data Name="AppName">FarCry4.exe</Data><Data Name="ModuleName">D3D11.dll</Data><Data Name="ExceptionCode">c0000005</Data><Data Name="FaultingOffset">000012ab</Data><Data Name="AppPath">private-path</Data>' + suffix
        bad = prefix + '<Data Name="AppName">FarCry4.exe</Data><Data Name="ModuleName">C:/private/file.dll</Data><Data Name="ExceptionCode">bad text</Data>' + suffix
        other = event.replace('FarCry4.exe','Other.exe')
        result = classify_application_errors('<Events>'+event*10+bad+other+'</Events>')
        self.assertEqual(result['matching_events'],11)
        self.assertEqual(result['details'],[{'module':'D3D11.dll','exception_code':'c0000005','fault_offset':'000012ab'}]*8)
        self.assertNotIn('details',classify_application_errors('<Events>'+bad+other+'</Events>'))

    def test_grouped_crash_or_unavailable_stops_even_on_zero_exit(self):
        from unittest.mock import patch
        for check in (None, {'status':'game_crash_event','matching_events':1},
                      {'status':'unavailable','matching_events':None},
                      {'status':'no_matching_event','matching_events':False}):
            with self.subTest(check=check):
                report=self.payload/'session.json'
                report.write_text(json.dumps({"source_commit":"a"*40,"mode":"viewport",
                    "game_verified":False,"deployable":False,"process_exit_code":0,
                    "application_crash_check":check,
                    "cleanup":{"removed":list(NAMES),"retained":[]},
                    "logs":self.publication_log()}))
                with patch('private_ngx_trial.current_source_commit',return_value='a'*40), \
                     patch('private_ngx_trial.run',return_value=report) as launch, \
                     patch('builtins.input') as answer:
                    self.assertFalse(run_group(self.folder,self.payload,'guid'))
                    self.assertEqual(launch.call_count,1)
                    answer.assert_not_called()

    def test_grouped_functional_campaign(self):
        from unittest.mock import patch
        for completed, exit_code, retained, answers, expected_calls, published in (
            (True,0,[],["y","y"],2,True),
            (False,0,[],["n"],1,True),
            (False,0,[],["y"],1,False),
            (False,1,[],[],1,True),
            (False,0,[NAMES[0]],[],1,True),
        ):
            with self.subTest(completed=completed,exit_code=exit_code,retained=retained,answers=answers):
                existing=set(self.payload.glob('group-*.json'))
                report=self.payload/'session.json'
                report.write_text(json.dumps({"source_commit":"a"*40,"mode":"viewport",
                    "game_verified":False,"deployable":False,"process_exit_code":exit_code,
                    "application_crash_check":{"status":"no_matching_event","matching_events":0},
                    "cleanup":{"removed":list(NAMES),"retained":retained},
                    "logs":self.publication_log() if published else {}}))
                with patch('private_ngx_trial.current_source_commit',return_value='a'*40), \
                     patch('private_ngx_trial.run',return_value=report) as launch, \
                     patch('private_ngx_trial.require_closed'), \
                     patch('builtins.input',side_effect=answers):
                    self.assertEqual(run_group(self.folder,self.payload,'guid'),completed)
                self.assertEqual(launch.call_count,expected_calls)
                self.assertEqual([call.kwargs['campaign'] for call in launch.call_args_list],list(CAMPAIGNS[:expected_calls]))
                self.assertTrue(all(call.kwargs['viewport_trial'] for call in launch.call_args_list))
                outputs=set(self.payload.glob('group-*.json'))-existing
                self.assertEqual(len(outputs),1)
                result=json.loads(outputs.pop().read_text())
                self.assertEqual(result['completed'],completed)
                self.assertFalse(result['game_verified'])
                self.assertFalse(result['deployable'])

    @staticmethod
    def projection_publication_log():
        # Ten consecutive 60-Present windows (600 images).
        rows = [f"sample={8+i} present={60*(i+1)} present_join={20+60*i} compose_ok={20+60*i} jitter_ok={100+300*i} geometry_rejected=2 history_discard=0"
                for i in range(11)]
        return {"trial.ngx-progress.log": rows}

    def test_jitter_only_numeric_gate(self):
        from private_ngx_trial import sustained_jitter_only
        marker="native_jitter_only_completed pid=1 tid=2 value=0x00000000"
        row="sample=25 present=1260 jitter_only_native_frames=600 jitter_only_shifted_frames=600 jitter_only_failed=0 jitter_ok=600 jitter_rejected=0 depth_route=0 motion_captured=0 copy_joined=0 compose_attempt=0 compose_ok=0 present_join=0"
        rec={"mode":"jitter_only","logs":{"trial.ngx-trial.log":[marker],"trial.ngx-progress.log":[row]}}
        self.assertTrue(sustained_jitter_only(rec))
        for changed in (row.replace("jitter_only_shifted_frames=600","jitter_only_shifted_frames=599"),row.replace("jitter_rejected=0","jitter_rejected=1"),row.replace("compose_attempt=0","compose_attempt=1"),
                        row.replace("present=1260","present=1199")):
            rec["logs"]["trial.ngx-progress.log"]=[changed]
            self.assertFalse(sustained_jitter_only(rec))
        rec["logs"]["trial.ngx-progress.log"]=[row.replace("sample=25","sample=24").replace("present=1260","present=1200").replace("compose_attempt=0","compose_attempt=1"),row]
        self.assertFalse(sustained_jitter_only(rec))
        def sample(i,p,n,s,j):
            return row.replace("sample=25",f"sample={i}").replace("present=1260",f"present={p}").replace(
                "jitter_only_native_frames=600",f"jitter_only_native_frames={n}").replace(
                "jitter_only_shifted_frames=600",f"jitter_only_shifted_frames={s}").replace("jitter_ok=600",f"jitter_ok={j}")
        rec["logs"]["trial.ngx-progress.log"]=[sample(8,60,59,0,0),sample(9,120,20,0,0),
            sample(19,720,600,0,0),sample(29,1320,600,600,600)]
        self.assertTrue(sustained_jitter_only(rec))
        rec["logs"]["trial.ngx-progress.log"]=[sample(8,60,59,0,0),sample(9,120,20,0,0),
            sample(19,720,600,0,0),sample(20,780,599,0,0),sample(30,1380,600,600,600)]
        self.assertFalse(sustained_jitter_only(rec))
        rec["logs"]["trial.ngx-progress.log"]=[sample(8,60,0,0,0),sample(9,120,600,0,0),sample(29,1320,600,600,600)]
        self.assertFalse(sustained_jitter_only(rec))
        self.assertEqual(trial_env("r","d","g","t",jitter_only=True)["FC4_ENHANCED_NGX_JITTER_ONLY"],"1")
        with self.assertRaises(ValueError):trial_env("r","d","g","t",coverage_only=True,jitter_only=True)

    def test_coverage_only_numeric_gate(self):
        from private_ngx_trial import sustained_coverage_preflight
        marker="native_projection_coverage_only pid=1 tid=2 value=0x00000000"
        zeros=" jitter_ok=0 jitter_rejected=0 depth_route=0 motion_captured=0 compose_attempt=0 compose_ok=0 present_join=0"
        rows=[f"sample={8+i} present={60*(i+1)} coverage_scene_present={60*i} coverage_sealed_present={57*i}"+zeros for i in range(11)]
        rec={"mode":"coverage_only","logs":{"trial.ngx-trial.log":[marker],"trial.ngx-progress.log":rows}}
        self.assertTrue(sustained_coverage_preflight(rec))
        for modified in (rows[:-1],rows[:4]+rows[5:],rows[:-1]+[rows[-1].replace("coverage_sealed_present=570","coverage_sealed_present=569")],
                         rows[:-1]+[rows[-1].replace("jitter_ok=0","jitter_ok=1")]):
            rec["logs"]["trial.ngx-progress.log"]=modified
            self.assertFalse(sustained_coverage_preflight(rec))
        self.assertEqual(trial_env("r","d","g","t",coverage_only=True)["FC4_ENHANCED_NGX_COVERAGE_ONLY"],"1")
        with self.assertRaises(ValueError):trial_env("r","d","g","t",True,coverage_only=True)

    def test_observer_snapshot_accounting(self):
        from private_ngx_trial import observer_aggregate_status, observer_census_status
        ref="vs= ps="+"b"*64+" class=0 vertexReason=3 vertexReasonName=layout depthOnly=0 material=0 materialReason=0 materialRefusal=none hr=0x80070057 stage=3 reason=vertex_unregistered count=2"
        state=",".join(["0"]*15)
        surfaces="".join(f" slot{i}="+",".join(["0"]*12) for i in range(9))
        row=f"vs= ps={'b'*64} stage=5 count=2 state={state}"+surfaces
        head="present=60 total=2 overflow=0"
        logs={"trial.ngx-refusals.log":[head,ref],"trial.ngx-raster.log":[head,row],
              "trial.ngx-pairs.log":[head,row]}
        self.assertEqual(observer_census_status(logs)["status"],"accounted_snapshots")
        self.assertFalse(observer_census_status(logs)["all_draws_evaluated"])
        self.assertEqual(observer_aggregate_status([head,ref],512)["stage_counts"],{"3":2})
        self.assertEqual(observer_aggregate_status([head,ref[:-1]],512)["status"],"invalid_or_incomplete")
        self.assertEqual(observer_aggregate_status([head,ref,ref],512)["status"],"invalid_or_incomplete")
        logs["trial.ngx-pairs.log"]=["present=60 total=3 overflow=1",row]
        self.assertEqual(observer_census_status(logs)["status"],"overflow")
        logs["trial.ngx-pairs.log"]=["present=59 total=2 overflow=0",row]
        self.assertEqual(observer_census_status(logs)["status"],"inconsistent_snapshots")
        logs["trial.ngx-pairs.log"]=[head,row,""]
        self.assertEqual(observer_census_status(logs)["status"],"incomplete_or_invalid")
        logs['trial.ngx-pairs.log']=[head+' disposition=1',row.replace('stage=5','stage=11')]
        terminal=observer_census_status(logs)
        self.assertEqual(terminal['status'],'accounted_snapshots')
        self.assertTrue(terminal['terminal_dispositions'])
        self.assertEqual(terminal['dispositions'],{'other_depth':2})
        self.assertFalse(terminal['all_draws_evaluated'])
        logs['trial.ngx-pairs.log'][1]=row.replace('stage=5','stage=16')
        self.assertEqual(observer_census_status(logs)['status'],'incomplete_or_invalid')

    def test_structural_survey_independent_of_admission(self):
        from private_ngx_trial import structural_survey_status, observer_census_status
        slots="".join(f" slot{i}="+",".join(["0"]*12) for i in range(9))
        def row(vs,ps,stage,n,selected):
            state=str(selected)+","+",".join(["0"]*14)
            return f"vs={vs*64} ps={ps*64} stage={stage} count={n} state={state}"+slots
        head="present=60 total=20 overflow=0"
        rows=[head+" structural=1",row("a","b",13,8,0),row("a","b",13,2,1),
              row("c","d",49,6,1),row("e","f",19,4,1)]
        survey=structural_survey_status(rows)
        self.assertEqual(survey["status"],"accounted_snapshot")
        self.assertEqual(survey["top3_unproven_observed_pairs"][0]["draws"],10)
        self.assertEqual(survey["top3_unproven_selected_pairs"][0]["raster_class"],"ds_unknown")
        self.assertFalse(survey["full_draw_admission_evaluated"])
        for malformed in (rows[:1]+[rows[1].replace("stage=13","stage=14")]+rows[2:],
                          rows[:1]+[rows[1].replace("stage=13","stage=1")]+rows[2:],
                          [head]+rows[1:]):
            self.assertEqual(structural_survey_status(malformed)["status"],"invalid_or_incomplete")
        self.assertEqual(structural_survey_status(None)["status"],"unavailable")
        logs={"trial.ngx-structural.log":rows,
              "trial.ngx-pairs.log":[head+" disposition=1",row("a","b",12,20,0)]}
        self.assertFalse(observer_census_status(logs)["all_draws_evaluated"])
        logs["trial.ngx-pairs.log"]=["present=59 total=20 overflow=0 disposition=1",row("a","b",12,20,0)]
        self.assertEqual(observer_census_status(logs)["status"],"inconsistent_snapshots")

    def test_permissive_first_publication_and_refusal_ranking(self):
        from private_ngx_trial import permissive_publication_observation, permissive_refusal_ranking
        def marker(name,value=0,tid=2):
            return f"{name} pid=1 tid={tid} value=0x{value:08x}"
        labels=("diagnostic_permissive_mode","diagnostic_native_interval_ready","diagnostic_warmup_armed",
                "diagnostic_geometry_submitted","diagnostic_partial_raster_sealed","diagnostic_compose_submitted",
                "diagnostic_compose_present_join")
        markers=[marker(n) for n in labels]
        sample="sample=8 present=60 jitter_ok=12 diagnostic_seal=10 diagnostic_compose=1 diagnostic_present=1 seal_ok=0 compose_ok=0 present_join=0"
        logs={"trial.ngx-permissive.log":markers,"trial.ngx-host.log":[marker("host_ngx_start_return")],
              "trial.ngx-eval.log":[marker("ngx_evaluate_enter"),marker("ngx_evaluate_succeeded",1),marker("ngx_output_handoff_succeeded")],
              "trial.ngx-progress.log":[sample]}
        record={"mode":"permissive_diagnostic","logs":logs}
        def observe():return permissive_publication_observation(record)
        result=observe()
        self.assertEqual(result["status"],"publication_observed")
        self.assertEqual(result["sampled_joined_images"],1)
        record["application_crash_check"]={"status":"game_crash_event","matching_events":1}
        crashed=observe()
        self.assertEqual(crashed["status"],"publication_observed_with_crash")
        self.assertEqual(crashed["sampled_joined_images"],1)
        self.assertTrue(crashed["fault_evidence"])
        self.assertTrue(crashed["application_crash_observed"])
        self.assertFalse(crashed["game_verified"])
        record.pop("application_crash_check")
        writer=marker("diagnostic_scene_writer interval=5 ordinal=792787 native_color=1 state=none")
        logs["trial.ngx-permissive.log"]=markers[:5]+[writer]+markers[5:]
        self.assertEqual(observe()["status"],"publication_observed")
        logs["trial.ngx-permissive.log"]=markers[:5]+[writer]+markers[5:-1]+[marker("diagnostic_shifted_interval_aborted",1),marker("diagnostic_history_discarded",1)]
        logs["trial.ngx-progress.log"]=[sample.replace("diagnostic_present=1","diagnostic_present=0")]
        result=observe()
        self.assertEqual(result["status"],"route_incomplete")
        self.assertTrue(result["shifted_interval_aborted"])
        self.assertTrue(result["history_discard_observed"])
        self.assertEqual(result["sampled_joined_images"],0)
        for bad in (writer.replace("state=none","state=blend_or_mask"),writer.replace("tid=2","tid=3")):
            logs["trial.ngx-permissive.log"]=markers[:5]+[bad]+markers[5:]
            self.assertEqual(observe()["status"],"invalid_evidence")
        logs["trial.ngx-permissive.log"]=markers[:5]+[writer,writer]+markers[5:]
        self.assertEqual(observe()["status"],"invalid_evidence")
        logs["trial.ngx-permissive.log"]=markers
        logs["trial.ngx-progress.log"]=[sample]
        for key in ("game_verified","deployable","strict_qualification_allowed","visual_quality_verified"):
            self.assertFalse(result[key])
        logs["trial.ngx-progress.log"]=[sample.replace("diagnostic_present=1","diagnostic_present=0")]
        self.assertEqual(observe()["status"],"publication_markers_only")
        for bad in (sample.replace("diagnostic_present=1","diagnostic_present=2"),
                    sample.replace("compose_ok=0","compose_ok=1"),sample+" "):
            logs["trial.ngx-progress.log"]=[bad]
            self.assertEqual(observe()["status"],"invalid_evidence")
        logs["trial.ngx-progress.log"]=[sample.replace("diagnostic_seal=10","diagnostic_seal=61")]
        self.assertEqual(observe()["status"],"invalid_evidence")
        logs["trial.ngx-progress.log"]=[sample]
        logs["trial.ngx-permissive.log"]=markers+[marker("diagnostic_partial_raster_miss",1)]
        result=observe()
        self.assertTrue(result["partial_raster_miss_observed"])
        self.assertEqual(result["status"],"publication_observed")
        logs["trial.ngx-permissive.log"]=markers
        logs["trial.ngx-eval.log"].append(marker("ngx_evaluate_failed",0x80004005))
        result=observe()
        self.assertTrue(result["evaluation_failure_evidence"])
        self.assertEqual(result["status"],"publication_observed")
        logs["trial.ngx-eval.log"].pop()
        logs["trial.ngx-eval.log"].append(marker("ngx_output_handoff_failed",0x80004005))
        self.assertTrue(observe()["output_handoff_failure_evidence"])
        logs["trial.ngx-eval.log"].pop()
        logs["trial.ngx-permissive.log"]=markers[:-1]+[marker(labels[-1],tid=3)]
        self.assertEqual(observe()["status"],"invalid_evidence")
        logs["trial.ngx-permissive.log"]=markers[:3]+markers[4:]
        self.assertEqual(observe()["status"],"invalid_evidence")
        logs["trial.ngx-permissive.log"]=markers
        logs.pop("trial.ngx-progress.log")
        self.assertEqual(observe()["status"],"publication_markers_only")
        record["logs"]["trial.ngx-progress.log"]=[sample]
        logs["trial.ngx-permissive.log"]=markers+[marker("diagnostic_shifted_interval_aborted",1)]
        self.assertTrue(observe()["shifted_interval_aborted"])
        logs["trial.ngx-fault.log"]=[]
        self.assertTrue(observe()["fault_evidence"])
        logs["trial.ngx-eval.log"][1]=marker("ngx_evaluate_succeeded",1,tid=3)
        self.assertEqual(observe()["status"],"sdk_witness_missing_or_invalid")
        self.assertEqual(permissive_publication_observation(None)["status"],"invalid_evidence")
        slots="".join(f" slot{i}="+",".join(["0"]*12) for i in range(9))
        def refusal(vs,n,selected,variant=0):
            state=",".join(map(str,[selected,variant]+[0]*13))
            return f"vs={vs*64} ps={'b'*64} stage=3 count={n} state={state}"+slots
        rows=["present=60 total=14 overflow=1",refusal("a",4,1),refusal("a",3,1,1),
              refusal("c",2,1),refusal("d",4,0)]
        rank=permissive_refusal_ranking(rows)
        self.assertEqual(rank["status"],"overflow")
        self.assertEqual(rank["top3_selected_pairs"][0]["refused_draws"],7)
        self.assertEqual(len(rank["top3_selected_pairs"]),2)
        self.assertFalse(rank["ranking_complete"])
        complete=permissive_refusal_ranking(["present=60 total=9 overflow=0",refusal("a",4,1),refusal("a",3,1,1),refusal("d",2,0)])
        self.assertEqual(complete["status"],"accounted_snapshot")
        self.assertTrue(complete["ranking_complete"])
        self.assertTrue(complete["retained_snapshot_complete"])
        self.assertEqual(complete["selected_refusal_draws"],7)
        self.assertEqual(complete["selected_pair_count"],1)
        self.assertFalse(complete["full_draw_admission_evaluated"])
        self.assertEqual(permissive_refusal_ranking(rows+[""])["status"],"invalid_or_incomplete")

    def test_terminal_passthrough_hook_entry_coverage(self):
        import re
        source=(Path(__file__).resolve().parent.parent/"native-runtime"/"native_hooks.cpp").read_text(encoding="utf-8")
        hooks=re.findall(r"(?:HRESULT|void) STDMETHODCALLTYPE (hook\w+)\([^{}]*?\) noexcept \{\s*([^\n]+)",source)
        self.assertGreaterEqual(len(hooks),39)
        names=set()
        lifecycle={"hookPrivateResizeBuffers","hookPrivateResizeBuffers1"}
        for name,first in hooks:
            self.assertNotIn(name,names)
            names.add(name)
            if name in lifecycle:
                self.assertIn("ownerBefore=captureThread()",first)
            else:
                self.assertRegex(first,r"^if\(privateTerminalBypass\(\)\)return orig\w+\(.*\);$")
        self.assertTrue(lifecycle<=names)
        # The owner check must precede the read of the owner-only policy.
        self.assertRegex(source,r"if\(fc4native::privatePrototypeLiveBuilt\(\)&&captureThread\(\)&&!ignoreBoundary&&\s*privatePermissiveDiagnostic&&combinedGeometry&&publicationActivationSink&&\s*chain==captureChain\(\)&&!insideDraw&&!overlayInternal\)\{")
        present=source.split("STDMETHODCALLTYPE hookPresent(",1)[1].split("bool installPresent(",1)[0]
        stop=present.split("// At this point the owner has already executed",1)[1].split("if(traceIdentity",1)[0]
        self.assertIn("prototypeTerminalRequired(failedInterval,geometryFault,contextConflict.load(),\n            privateResizeGuard.suspended(),nativeQueries.lossMask())",stop)
        self.assertLess(stop.index("if(!failedInterval)liveDlaaRoute.invalidateLiveInterval();"),stop.index("privateTerminalPassthrough.latchAfterBoundary(true,terminal,true)"))
        self.assertLess(present.index("privateTrialComposed=privateTrialEvaluated=false;"),present.index("prototypeTerminalRequired("))
        self.assertNotIn("nativeQueries.clear()",stop)

    def test_terminal_passthrough_after_native_return(self):
        source=(Path(__file__).resolve().parent.parent/"native-runtime"/"native_hooks.cpp").read_text(encoding="utf-8")
        calls={
            "hookPSSetShader":"origBind(c,s,instances,count);",
            "hookUnmap":"origUnmap(c,r,sub);",
            "hookCopyRegion":"origCopyRegion(c,dst,sub,x,y,z,src,srcSub,box);",
            "hookCopyResource":"origCopyResource(c,dst,src);",
            "hookUpdate":"origUpdate(c,dst,sub,box,data,row,slice);",
            "hookCopyRegion1":"origCopyRegion1(c,dst,sub,x,y,z,src,srcSub,box,flags);",
            "hookUpdate1":"origUpdate1(c,dst,sub,box,data,row,slice,flags);",
            "hookDiscardResource":"origDiscardResource(c,dst);",
            "hookEnd":"origEnd(c,a);",
            "hookExecute":"origExecute(c,list,restore);",
            "hookMap":"const auto hr=origMap(c,r,sub,type,flags,mapped);",
        }
        for name,call in calls.items():
            body=source.split("STDMETHODCALLTYPE "+name+"(",1)[1].split("\n}",1)[0]
            ret="return hr;" if name=="hookMap" else "return;"
            self.assertIn("\n    "+call+"\n    if(privateTerminalBypass())"+ret,body,name)
        present=source.split("STDMETHODCALLTYPE hookPresent(",1)[1].split("\n}",1)[0]
        post=present.split("const auto hr=origPresent(chain,interval,flags);",1)[1]
        for cleanup in ("presentComposedHold=nullptr;composedSource.reset();",
                        "presentTailWitness=nullptr;", "presentMutationWitness=nullptr;"):
            self.assertLess(post.index(cleanup),post.index("if(privateTerminalBypass()){inside=false;return hr;}"))
        self.assertLess(post.index("if(privateTerminalBypass()){inside=false;return hr;}"),post.index("queryClearAfterPresent"))
        for name,detach in (("setNativeDlaaRoute","if(!callbacks)"),("FC4SetNativeGeometryRoute","if(!cb)"),
                            ("FC4SetNativeDlaaCombinedRoute","if(!cb)")):
            body=source.split("HRESULT "+("WINAPI " if name.startswith("FC4") else "")+name+"(",1)[1].split("\n}",1)[0]
            self.assertLess(body.index(detach),body.index("if(privateTerminalBypass())return E_UNEXPECTED;"))
        for name in ("hookPrivateResizeBuffers","hookPrivateResizeBuffers1"):
            body=source.split("STDMETHODCALLTYPE "+name+"(",1)[1].split("\n}",1)[0]
            self.assertIn("suspendPrivateResize(chain)",body)
            self.assertIn("suspendLostDevice(chain,hr)",body)
            self.assertNotIn("privateTerminalBypass()",body)

    def test_terminal_passthrough_observation(self):
        from private_ngx_trial import terminal_passthrough_observation
        name="trial.ngx-terminal.log"
        line="diagnostic_terminal_native_passthrough pid=1 tid=2 value=0x00000000"
        def read(rows):
            return terminal_passthrough_observation({"mode":"permissive_diagnostic","logs":{name:rows}})
        self.assertEqual(read([line])["status"],"observed")
        self.assertFalse(read([line])["activation_allowed"])
        for rows in ([line,line],[line,""],[line.replace("value=0x00000000","value=0x80004005")]):
            self.assertEqual(read(rows)["status"],"invalid_evidence")

    def test_deferred_activation_census(self):
        from private_ngx_trial import deferred_activation_census
        name="trial.ngx-deferred-census.log"
        first="deferred_census seq=1 ms=5000 n=300 ok=260 unsafe=0 miss=30 burst=10 busy=0 dup=0 max_create=12 best_ms=2000 max_gap=80 pid=1 tid=2 value=0x00000000"
        second="deferred_census seq=2 ms=10000 n=600 ok=530 unsafe=0 miss=50 burst=20 busy=0 dup=0 max_create=12 best_ms=4000 max_gap=90 pid=1 tid=2 value=0x00000000"
        def read(rows):
            return deferred_activation_census({"mode":"permissive_diagnostic","logs":{name:rows}})
        self.assertEqual(read([first,second])["snapshots"][-1]["best_ms"],4000)
        self.assertFalse(read([first,second])["activation_allowed"])
        for rows in ([first,first],[second],[first,second.replace("tid=2","tid=3")],
                     [first,second.replace("burst=20","burst=9")],
                     [first,second.replace("ms=10000","ms=9999")],[first,""]):
            self.assertEqual(read(rows)["status"],"invalid_evidence")

    def test_diagnostic_warmup_observation(self):
        from private_ngx_trial import diagnostic_warmup_observation
        name="trial.ngx-warmup.log"
        def line(label,value=0,tid=2):
            return f"{label} pid=1 tid={tid} value=0x{value:08x}"
        exact=line("diagnostic_exact_native_present")
        first=line("diagnostic_native_streak count=1")
        second=line("diagnostic_native_streak count=2")
        fail=line("diagnostic_sealed_present_refusal bit=2 mask=12 streak=2",1)
        def read(rows):
            return diagnostic_warmup_observation({"mode":"permissive_diagnostic","logs":{name:rows}})
        wait=line("native_deferred_activation_wait")
        stable=line("native_deferred_activation_stable")
        missing=line("native_deferred_activation_witness_missing",1)
        self.assertEqual(read([wait])["deferred_activation"]["status"],"waiting")
        self.assertEqual(read([wait,missing,stable,exact,first])["deferred_activation"]["status"],"stable")
        self.assertFalse(read([wait,stable])["activation_allowed"])
        for rows in ([stable],[wait,wait],[wait,missing,missing],[wait,stable,missing],[wait,stable.replace("tid=2","tid=3")]):
            self.assertEqual(read(rows)["status"],"invalid_evidence")
        good=read([exact,first,second,fail])
        self.assertEqual(good["status"],"observed")
        self.assertEqual(good["max_observed_native_streak"],2)
        self.assertEqual(good["sealed_present_refusals"][0]["reason"],"publication_not_ready")
        self.assertFalse(good["activation_allowed"])
        self.assertEqual(read([fail])["status"],"observed")
        fast=line("diagnostic_prototype_fast_arm")
        self.assertTrue(read([fast])["prototype_fast_arm_observed"])
        self.assertEqual(read([fast])["max_observed_native_streak"],0)
        endpoint=line("diagnostic_prototype_endpoint_arm mask=65 mutation=1 query_epoch=0")
        armed=read([fast,endpoint])
        self.assertEqual(armed["status"],"observed")
        self.assertEqual(armed["prototype_endpoint_arm"],{"prior_mask":65,"mutation_observed":True,"query_epoch_changed":False})
        self.assertFalse(armed["activation_allowed"])
        for rows in ([endpoint],[fast,endpoint,endpoint],
                     [fast,endpoint.replace("mask=65","mask=97")],
                     [fast,endpoint.replace("mutation=1","mutation=0")],
                     [fast,endpoint.replace("tid=2","tid=3")]):
            self.assertEqual(read(rows)["status"],"invalid_evidence")
        self.assertEqual(read([fast,endpoint.replace("mutation=1 query_epoch=0","mutation=0 query_epoch=1")])["status"],"observed")
        for rows in ([fast,fast],[exact,first,fast],[fast,exact,first]):
            self.assertEqual(read(rows)["status"],"invalid_evidence")
        for rows in ([first],[exact,second],[exact,first,first],[fail,fail],
                     [fail.replace("mask=12","mask=8")],[fail.replace("tid=2","tid=3"),exact],[fail,""]):
            self.assertEqual(read(rows)["status"],"invalid_evidence")
        (self.payload/name).write_bytes(("\n".join([exact,first,second,fail])+"\n").encode("ascii"))
        report=json.loads(collect_trial_report(self.payload,"a"*40,None,mode="permissive_diagnostic").read_text())
        self.assertEqual(report["diagnostic_warmup"]["max_observed_native_streak"],2)
        self.assertFalse(report["strict_qualification_allowed"])

    def test_permissive_diagnostic_disjoint_mode(self):
        from private_ngx_trial import trial_env, sustained_coverage_preflight, sustained_jitter_only
        name='FC4_ENHANCED_NGX_PERMISSIVE_DIAGNOSTIC'
        self.assertNotIn(name,trial_env('r','d','g','t'))
        env=trial_env('r','d','g','t',permissive_diagnostic=True)
        self.assertEqual(env[name],'1')
        self.assertEqual(env['FC4_ENHANCED_NGX_ARCHIVED_TRIAL'],'1')
        self.assertEqual(env['FC4_ENHANCED_NGX_AUTO_ATTACH'],'1')
        self.assertEqual(env['FC4_ENHANCED_NGX_SERIAL_RENDER_TRIAL'],'1')
        source=(Path(__file__).resolve().parents[1]/'audit/private_ngx_trial.py').read_text(encoding='utf-8')
        self.assertIn('trial_build_identity(build,current_source_commit(),permissive_diagnostic=permissive_diagnostic)',source)
        hooks=(Path(__file__).resolve().parents[1]/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        self.assertIn('if(privatePermissiveDiagnostic)privateDiagnosticTrace.event(L".ngx-permissive.log",7,"diagnostic_partial_raster_miss",S_FALSE);',hooks)
        self.assertIn('if(privatePermissiveDiagnostic)privateDiagnosticTrace.event(L".ngx-permissive.log",8,"diagnostic_history_discarded",S_FALSE);',hooks)
        self.assertIn('if(privatePermissiveDiagnostic)privateDiagnosticTrace.event(L".ngx-permissive.log",9,"diagnostic_native_interval_ready");',hooks)
        # Match the opt-in discovery family to the post-attach camera observer.
        discovery=hooks[hooks.index("extern \"C\" BOOL WINAPI FC4EnableNativePublicationActivation"):hooks.index("extern \"C\" HRESULT WINAPI FC4ReadSelectedPublicationChain")]
        self.assertIn("diagnosticDiscovery=qualityPrepareOnly==FALSE&&fc4native::privatePermissiveBuilt()&&\n        fc4native::privatePermissiveRequested()",discovery)
        self.assertIn("diagnosticDiscovery||(qualityPrepareOnly==TRUE",discovery)
        self.assertIn("sharedRasterDiscovery||latePublication.qualityDiscovery())?sharedCameraCandidate(c):cameraCapture.matchesLiveCamera(c)",hooks)
        self.assertIn("if(privatePermissiveDiagnostic&&!geometryFrame.rejected())observeSharedCamera(c,true);",hooks)
        writer=hooks[hooks.index("void recordSceneDraw("):hooks.index("void recordSceneCompute(")]
        self.assertIn("const bool diagnostic=privatePermissiveDiagnostic&&publicationActivationSink;",writer)
        self.assertIn("const bool trackColorWrites=shared||diagnostic;",writer)
        self.assertIn("if(trackColorWrites&&!outputs.writes(index,true))continue;",writer)
        self.assertIn("diagnostic?outputs.singleSceneSlotZeroCandidate(writers):writers==1;",writer)
        self.assertIn("std::string_view(writer.pixelSha256,64)==fc4native::archivedFp16Writer",writer)
        self.assertLess(writer.index("sceneWriters.recordOutputUavs("),writer.index("if(trackColorWrites&&!outputs.writes"))
        self.assertLess(writer.index("geometryFrame.observeSealedDepthWrite("),writer.index("if(trackColorWrites&&!outputs.writes"))
        self.assertIn('!retainedLateDepth&&geometryFrame.observeSealedDepthWrite',writer)
        self.assertIn('liveDlaaRoute.notePrototypeLateDepth(c,depth.Get(),commandOrdinal)',writer)
        self.assertIn('privatePermissiveDiagnostic&&',writer)
        self.assertIn('!nativeQueries.lossMask()',writer)
        self.assertIn('privateLateDepthTrace.event(L".ngx-late-depth.log",0,label,S_FALSE)',writer)
        temporal=(Path(__file__).resolve().parents[1]/'src/native_dlaa_session.cpp').read_text(encoding='utf-8')
        conversion=(Path(__file__).resolve().parents[1]/'src/dunia_conversion.cpp').read_text(encoding='utf-8')
        frame=(Path(__file__).resolve().parents[1]/'src/d3d11_frame.cpp').read_text(encoding='utf-8')
        camera=temporal.split('static HRESULT WINAPI camera(',1)[1].split('static HRESULT WINAPI compose(',1)[0]
        self.assertIn('if(!b->projectionWitness)return E_INVALIDARG;',camera)
        self.assertLess(camera.index('matchesDiagnosticTemporalCandidate('),camera.index('if(b->cameraInterval)'))
        self.assertIn('else if(!matchesDuniaCenteredCamera(',camera)
        self.assertIn('if(prototype&&!(mask&1u)&&b->projectionWitness->readDiagnosticTemporalWitness(',camera)
        self.assertLess(camera.index('readDiagnosticTemporalWitness('),camera.index('if(b->cameraInterval)'))
        self.assertIn('candidate=retained;matched=true;',camera)
        self.assertIn('b->cameraWords=candidate;b->cameraInterval=interval;',camera)
        retained=conversion.split('bool DuniaProjectionWitness::readDiagnosticTemporalWitness(',1)[1].split('bool DuniaProjectionWitness::matchesPublicationCamera(',1)[0]
        for guard in ('i!=interval_', 'i!=temporalInterval_', 'matchesDiagnosticCamera(i,observer', 'nativeCameraShiftsAgree(', 'matchesPublicationCamera(i,temporal_', 'matchesDiagnosticTemporalCandidate(i,temporal_,motion'):
            self.assertIn(guard,retained)
        self.assertGreater(retained.index('out=temporal_'),retained.index('matchesDiagnosticTemporalCandidate('))
        self.assertIn('nativeCameraDecoderWordsAgree(',camera)
        self.assertIn('compose_projection_camera_mismatch',temporal)
        host=(Path(__file__).resolve().parents[1]/'private-ngx/ngx_proxy_host.cpp').read_text(encoding='utf-8')
        late=host.split('else if(h.trialSealedInterval==info->interval&&info->interval)',1)[1].split('else if(info->depthOnlyVerified)',1)[0]
        self.assertIn('h.motionInterval!=info->interval',late)
        self.assertIn('projectionLateColorAllowed(*info,bool(h.motionTarget),h.permissiveDiagnostic)',late)
        self.assertIn('h.binding.readOnlyMotionColor=true;',late)
        self.assertNotIn('pendingMotionTarget=',late)
        self.assertIn('completeDuniaCameraOnlyDiagnosticMotionContract',temporal)
        self.assertNotIn('e.incomingMotion.objectMotionVerified||b->permissiveDiagnostic',temporal)
        self.assertIn('e.cameraOnlyDiagnostic!=allowCameraOnlyDiagnostic',conversion)
        self.assertIn('f.cameraOnlyDiagnostic!=(incoming&&incoming->cameraOnly)',frame)
        self.assertIn('incoming->cameraOnly!=evidence.cameraOnlyDiagnostic',frame)
        for mode in ('evaluation_only','viewport_trial','coverage_only','jitter_only'):
            with self.assertRaises(ValueError):trial_env('r','d','g','t',permissive_diagnostic=True,**{mode:True})
        record={'mode':'permissive_diagnostic','logs':{}}
        self.assertFalse(sustained_coverage_preflight(record))
        self.assertFalse(sustained_jitter_only(record))

    def test_observer_expanded_log_collection(self):
        data=b"x"*(257*384+1)
        (self.payload/"trial.ngx-refusals.log").write_bytes(data)
        report=json.loads(collect_trial_report(self.payload,"a"*40,None,mode="coverage_only").read_text())
        self.assertIn("trial.ngx-refusals.log",report["logs"])
        self.assertEqual(report["logs"]["trial.ngx-refusals.log"][-1],"")
        self.assertEqual(report["observer_census"]["status"],"incomplete_or_invalid")

    def test_projection_600_present_gate(self):
        logs = self.projection_publication_log()
        logs["trial.ngx-trial.log"] = ["native_geometry_submitted pid=1 tid=2 value=0x00000000"]
        record = {"mode":"projection","logs":logs}
        rows = logs["trial.ngx-progress.log"]
        self.assertTrue(sustained_projection_publication(record))
        logs["trial.ngx-progress.log"] = rows[6:]+rows[:6]
        self.assertTrue(sustained_projection_publication(record))
        logs["trial.ngx-progress.log"] = rows[:-1]
        self.assertFalse(sustained_projection_publication(record))
        logs["trial.ngx-progress.log"] = rows[:5]+rows[6:]
        self.assertFalse(sustained_projection_publication(record))
        logs["trial.ngx-progress.log"] = rows+[rows[-1]]
        self.assertFalse(sustained_projection_publication(record))
        logs["trial.ngx-progress.log"] = rows[:5]+[row.replace("history_discard=0","history_discard=1") for row in rows[5:]]
        self.assertFalse(sustained_projection_publication(record))

    def test_projection_grouped_functional_gate(self):
        from unittest.mock import patch
        marker = "native_geometry_submitted pid=1 tid=2 value=0x00000000"
        for mode, markers, expected, calls in (
            ("projection",[marker],True,2),
            ("projection",[],False,1),
            ("projection",[marker,marker.replace("native_geometry","native_viewport_geometry")],False,1),
            ("viewport",[marker],False,1),
        ):
            with self.subTest(mode=mode,markers=markers):
                logs=self.projection_publication_log()
                logs["trial.ngx-trial.log"]=markers
                record={"source_commit":"a"*40,"mode":mode,
                        "game_verified":False,"deployable":False,"process_exit_code":0,
                        "application_crash_check":{"status":"no_matching_event","matching_events":0},
                        "cleanup":{"removed":list(NAMES),"retained":[]},"logs":logs}
                self.assertEqual(sustained_projection_publication(record),expected)
                report=self.payload/'session.json'
                report.write_text(json.dumps(record))
                with patch('private_ngx_trial.current_source_commit',return_value='a'*40), \
                     patch('private_ngx_trial.run',return_value=report) as launch, \
                     patch('private_ngx_trial.require_closed'), \
                     patch('builtins.input',side_effect=["y","y"]):
                    if mode!="projection":
                        with self.assertRaises(ValueError):
                            run_group(self.folder,self.payload,'guid',projection_trial=True)
                    else:
                        self.assertEqual(run_group(self.folder,self.payload,'guid',projection_trial=True),expected)
                self.assertEqual(launch.call_count,calls)
                self.assertTrue(all(call.kwargs["projection_trial"] and not call.kwargs["viewport_trial"]
                                    for call in launch.call_args_list))
                self.assertEqual([call.kwargs["campaign"] for call in launch.call_args_list],list(CAMPAIGNS[:calls]))

    def test_base_qualification_stage_sequence_and_stops(self):
        from unittest.mock import patch
        from private_ngx_trial import run_base_qualification, BASE_QUALIFICATION_STAGES
        identity={"source_commit":"a"*40,"proxy_sha256":{n:"b"*64 for n in NAMES},"ngx_runtime_sha256":"c"*64}
        zeros=" jitter_ok=0 jitter_rejected=0 depth_route=0 motion_captured=0 compose_attempt=0 compose_ok=0 present_join=0"
        coverage={"trial.ngx-trial.log":["native_projection_coverage_only pid=1 tid=2 value=0x00000000"],
            "trial.ngx-progress.log":[f"sample={8+i} present={60*(i+1)} coverage_scene_present={60*i} coverage_sealed_present={57*i}"+zeros for i in range(11)]}
        jitter={"trial.ngx-trial.log":["native_jitter_only_completed pid=1 tid=2 value=0x00000000"],
            "trial.ngx-progress.log":["sample=25 present=1260 jitter_only_native_frames=600 jitter_only_shifted_frames=600 jitter_only_failed=0 jitter_ok=600 jitter_rejected=0 depth_route=0 motion_captured=0 copy_joined=0 compose_attempt=0 compose_ok=0 present_join=0"]}
        projection=self.projection_publication_log()
        projection["trial.ngx-trial.log"]=["native_geometry_submitted pid=1 tid=2 value=0x00000000"]
        for failure,reason,calls in ((None,"all_experimental_stages_passed",3),
            ("coverage","numeric_gate_failed",1),("jitter","numeric_gate_failed",2),
            ("projection","numeric_gate_failed",3),("crash","crash_check_failed",1),
            ("cleanup","exit_or_rollback_failed",1),("water","camera_pair_requires_offline_review",1),
            ("visual","owner_visual_not_confirmed",1),("cancel","owner_cancelled",1),
            ("build","build_identity_changed",1),("query","query_proof_lost",1),
            ("abort","shifted_raster_aborted",1),("missing","blocker_evidence_unavailable",1)):
            with self.subTest(failure=failure):
                records=[]
                for i,(mode,logs) in enumerate(zip(BASE_QUALIFICATION_STAGES,(coverage,jitter,projection))):
                    record={"schema":1,"mode":mode,"source_commit":"a"*40,"build_identity":identity,
                        "game_verified":False,"deployable":False,"process_exit_code":0,
                        "cleanup":{"removed":list(NAMES),"retained":[]},
                        "application_crash_check":{"status":"no_matching_event","matching_events":0},
                        "logs":dict(logs)}
                    if not (i==0 and failure=="missing"):
                        loss=16 if i==0 and failure=="query" else 0
                        abort=1 if i==0 and failure=="abort" else 0
                        record["logs"]["trial.ngx-progress.log"]=[
                            line+f" query_loss={loss} query_blocked_samples=0 raster_abort={abort}"
                            for line in logs["trial.ngx-progress.log"]]
                    if failure==("coverage","jitter","projection")[i]:record["logs"]={}
                    if i==0 and failure=="crash":record["application_crash_check"]={"status":"unavailable"}
                    if i==0 and failure=="cleanup":record["cleanup"]["removed"]=[]
                    if i==0 and failure=="water":record["logs"]["trial.ngx-camera-pair.log"]=["partial"]
                    path=self.payload/f"base-{i}.json";path.write_text(json.dumps(record));records.append(path)
                if failure=="cancel":records[0]=None
                before=set(self.payload.glob("base-qualification-*.json"))
                changed={**identity,"ngx_runtime_sha256":"d"*64}
                identities=[(None,None,identity)]*2+[(None,None,changed)] if failure=="build" else None
                with patch('private_ngx_trial.current_source_commit',return_value="a"*40), \
                     patch('private_ngx_trial.trial_build_identity',return_value=(None,None,identity),side_effect=identities), \
                     patch('private_ngx_trial.run',side_effect=records) as launch, \
                     patch('private_ngx_trial.require_closed'), \
                     patch('builtins.input',return_value="n" if failure=="visual" else "y"):
                    self.assertEqual(run_base_qualification(self.folder,self.payload,"guid"),failure is None)
                self.assertEqual(launch.call_count,calls)
                for i,call in enumerate(launch.call_args_list):
                    self.assertEqual(call.kwargs["campaign"],"main_campaign")
                    self.assertEqual(call.kwargs["expected_identity"],identity)
                    self.assertTrue(call.kwargs[("coverage_only","jitter_only","projection_trial")[i]])
                result=json.loads((set(self.payload.glob("base-qualification-*.json"))-before).pop().read_text())
                self.assertEqual(result["stop_reason"],reason)
                self.assertFalse(result["activation_allowed"])
                self.assertFalse(result["game_verified"])

    def test_pre_dlaa_scene_gate(self):
        from private_ngx_trial import pre_dlaa_scene_gate
        from coverage_campaign_audit import NO_MUTATION
        mask="00000000,00000000,00000000,00000000,00000000,00ff0000,00300000,00000000"
        pre=f"patch mode=preflight interval=1 ordinal=2 epoch=3 mask={mask} pid=1 tid=2 value=0x00000000"
        sub=f"patch mode=submitted interval=601 ordinal=602 epoch=603 mask={mask} pid=1 tid=2 value=0x00000000"
        record={"mode":"coverage_only","process_exit_code":0,
                "cleanup":{"removed":list(NAMES),"retained":[]},
                "application_crash_check":{"status":"no_matching_event","matching_events":0},
                "logs":{"trial.ngx-trial.log":["native_projection_coverage_only pid=1 tid=2 value=0x00000000"],
                        "trial.ngx-host.log":["host_qualification_no_sdk pid=1 tid=2 value=0x00000000"],
                        "trial.ngx-patch-audit.log":[pre]}}
        def coverage(sealed):
            return [f"sample={i} present={60*(i+1)} coverage_scene_present={60*i} coverage_sealed_present={min(60*i,sealed)} "+
                    " ".join(k+"=0" for k in NO_MUTATION)+" copy_joined=0 query_loss=0 query_blocked_samples=0 raster_abort=0" for i in range(11)]
        record["logs"]["trial.ngx-progress.log"]=coverage(594)
        self.assertIsNone(pre_dlaa_scene_gate(record,"coverage_only"))
        host=record["logs"]["trial.ngx-host.log"]
        for name in ("trial.ngx-eval.log","trial.ngx-compose.log"):
            record["logs"][name]=[]
            self.assertEqual(pre_dlaa_scene_gate(record,"coverage_only"),"unexpected_temporal_log")
            del record["logs"][name]
            record["invalid_logs"]=[name]
            self.assertEqual(pre_dlaa_scene_gate(record,"coverage_only"),"unexpected_temporal_log")
        record["invalid_logs"]=[]
        for bad in ("",None,"truncated","bad pid=0 tid=2 value=0x00000000"):
            record["logs"]["trial.ngx-host.log"]=host+[bad]
            self.assertEqual(pre_dlaa_scene_gate(record,"coverage_only"),"qualification_no_sdk_evidence_missing")
        markers=record["logs"]["trial.ngx-trial.log"]
        record["logs"]["trial.ngx-host.log"]=host
        for bad in ("",None,"partial"):
            record["logs"]["trial.ngx-trial.log"]=markers+[bad]
            self.assertEqual(pre_dlaa_scene_gate(record,"coverage_only"),"runtime_marker_identity_mismatch")
        record["logs"]["trial.ngx-trial.log"]=markers+["native_geometry_submitted pid=1 tid=2 value=0x00000000"]
        self.assertEqual(pre_dlaa_scene_gate(record,"coverage_only"),"unexpected_modified_submission")
        record["logs"]["trial.ngx-trial.log"]=markers
        record["logs"]["trial.ngx-host.log"]=[]
        self.assertEqual(pre_dlaa_scene_gate(record,"coverage_only"),"qualification_no_sdk_evidence_missing")
        record["logs"]["trial.ngx-host.log"]=[host[0].replace("pid=1","pid=2")]
        self.assertEqual(pre_dlaa_scene_gate(record,"coverage_only"),"qualification_no_sdk_evidence_missing")
        record["logs"]["trial.ngx-host.log"]=host+["qualification_unexpected_capture pid=1 tid=2 value=0x8000ffff"]
        self.assertEqual(pre_dlaa_scene_gate(record,"coverage_only"),"qualification_unexpected_sdk_path")
        record["logs"]["trial.ngx-host.log"]=host+["host_ngx_start_enter pid=1 tid=2 value=0x00000000"]
        self.assertEqual(pre_dlaa_scene_gate(record,"coverage_only"),"qualification_unexpected_sdk_path")
        record["logs"]["trial.ngx-host.log"]=host
        record["logs"]["trial.ngx-trial.log"].append("fc4_ngx_trial_suspended_resize pid=1 tid=2 value=0x00000001")
        self.assertEqual(pre_dlaa_scene_gate(record,"coverage_only"),"runtime_suspended")
        record["logs"]["trial.ngx-trial.log"].pop()
        record["logs"]["trial.ngx-resize.log"]=[]
        self.assertEqual(pre_dlaa_scene_gate(record,"coverage_only"),"runtime_suspended")
        del record["logs"]["trial.ngx-resize.log"]
        record["invalid_logs"]=["trial.ngx-resize.log"]
        self.assertEqual(pre_dlaa_scene_gate(record,"coverage_only"),"runtime_suspended")
        record["invalid_logs"]=[]
        record["logs"]["trial.ngx-patch-audit.log"]=[pre.replace("pid=1","pid=3")]
        self.assertEqual(pre_dlaa_scene_gate(record,"coverage_only"),"runtime_marker_identity_mismatch")
        record["logs"]["trial.ngx-patch-audit.log"]=[pre]
        record["invalid_logs"]=["trial.ngx-camera-pair.log"]
        self.assertEqual(pre_dlaa_scene_gate(record,"coverage_only"),"invalid_evidence_log")
        record["invalid_logs"]=[]
        record["logs"]["trial.ngx-progress.log"][-1]=coverage(594)[-1].replace("copy_joined=0","copy_joined=1")
        self.assertEqual(pre_dlaa_scene_gate(record,"coverage_only"),"unexpected_or_unobserved_copy_join")
        record["logs"]["trial.ngx-progress.log"]=coverage(593)
        self.assertEqual(pre_dlaa_scene_gate(record,"coverage_only"),"coverage_99_pct_window_missing")
        record["logs"]["trial.ngx-progress.log"]=coverage(594)
        record["logs"]["trial.ngx-patch-audit.log"]=[pre,sub]
        self.assertEqual(pre_dlaa_scene_gate(record,"coverage_only"),"unexpected_modified_submission")
        record["mode"]="jitter_only"
        record["logs"]["trial.ngx-trial.log"]=["native_jitter_only_completed pid=1 tid=2 value=0x00000000"]
        record["logs"]["trial.ngx-progress.log"]=["sample=20 present=1260 jitter_only_native_frames=600 jitter_only_shifted_frames=600 jitter_ok=600 jitter_only_failed=0 jitter_rejected=0 depth_route=0 motion_captured=0 copy_joined=0 compose_attempt=0 compose_ok=0 present_join=0 query_loss=0 query_blocked_samples=0 raster_abort=0"]
        self.assertIsNone(pre_dlaa_scene_gate(record,"jitter_only"))
        record["logs"]["trial.ngx-patch-audit.log"]=[pre]
        self.assertEqual(pre_dlaa_scene_gate(record,"jitter_only"),"nonzero_submission_patch_missing_or_unordered")
        record["logs"]["trial.ngx-patch-audit.log"]=[pre,sub]
        record["logs"]["trial.ngx-progress.log"][0]=record["logs"]["trial.ngx-progress.log"][0].replace("query_loss=0","query_loss=1")
        self.assertEqual(pre_dlaa_scene_gate(record,"jitter_only"),"query_or_raster_evidence_failed")

    def test_qualification_marker_collection_preserves_torn_records(self):
        from private_ngx_trial import qualification_marker_lines
        line="host_qualification_no_sdk pid=1 tid=2 value=0x00000000"
        for i,(data,valid) in enumerate(((line+"\n",True),(line,False),(line+"\n\n",False))):
            session=self.payload/f"markers-{i}";session.mkdir()
            for name in ("trial.ngx-trial.log","trial.ngx-host.log"):
                (session/name).write_bytes(data.encode("ascii"))
            report=json.loads(collect_trial_report(session,"a"*40,None).read_text())
            for name in ("trial.ngx-trial.log","trial.ngx-host.log"):
                self.assertEqual(qualification_marker_lines(report["logs"][name]),valid)

    def test_pre_dlaa_resume_revalidates_only_a_matching_paused_prefix(self):
        import copy
        from unittest.mock import patch
        from private_ngx_trial import load_pre_dlaa_resume,qualification_plan,qualification_installation_binding,qualification_scope_fields
        build=self.payload.resolve()
        source="a"*40
        identity={"source_commit":source,"proxy_sha256":{n:"b"*64 for n in NAMES},"ngx_runtime_sha256":"c"*64}
        installation=qualification_installation_binding(self.folder.resolve())
        stage,scene=qualification_plan()[0]
        sid="trial-"+"1"*32
        session=build/sid;session.mkdir()
        record={"schema":1,"scope":"private functional trial status only","source_commit":source,
                "build_identity":identity,"mode":stage,"campaign_requested":scene,"session_id":sid,
                "game_verified":False,"deployable":False}
        original=session/"trial-report.json"
        original.write_text(json.dumps(record),encoding="utf-8")
        row={"stage":stage,"scene":scene,"session_id":sid,"report":record,"numeric_pass":True,
             "owner_visual_observation":"no_anomaly_reported"}
        summary={**qualification_scope_fields(),"source_commit":source,
                 "build_identity":identity,"installation_binding":installation,"sessions":[row],
                 "completed":False,"stop_reason":"owner_paused_after_validated_scene","game_verified":False,
                 "deployable":False,"activation_allowed":False,"gpu_jitter_verified":False}
        saved=build/("pre-dlaa-qualification-"+"2"*32+".json")
        def write(value):
            saved.write_text(json.dumps(value),encoding="utf-8")
        def load():
            return load_pre_dlaa_resume(saved,build,source,identity,installation)
        write(summary)
        with patch("private_ngx_trial.pre_dlaa_scene_gate",return_value=None) as gate:
            self.assertEqual(load(),[row])
            gate.assert_called_once_with(record,stage)
            for key,value in (("source_commit","d"*40),("installation_binding","d"*64),
                              ("stop_reason","owner_visual_not_confirmed"),("completed",True),("activation_allowed",True),
                              ("schema",2),("scope","private A61/A62 scene qualification"),
                              ("numeric_scenes",["valley_of_the_yetis"]),("deferred_visual_scenes",[]),
                              ("deferred_visual_verified",True),("dlc_verified",True)):
                bad=copy.deepcopy(summary);bad[key]=value;write(bad)
                with self.assertRaises(ValueError):load()
            for key,value in (("stage","jitter_only"),("scene","base_water"),("numeric_pass",False),
                              ("owner_visual_observation","not_confirmed"),("session_id","../outside")):
                bad=copy.deepcopy(summary);bad["sessions"][0][key]=value;write(bad)
                with self.assertRaises(ValueError):load()
            bad=copy.deepcopy(summary);bad["sessions"][0]["report"]["mode"]="jitter_only";write(bad)
            with self.assertRaises(ValueError):load()
            write(summary)
            original.write_text(json.dumps({**record,"extra":1}),encoding="utf-8")
            with self.assertRaises(ValueError):load()
            original.write_text(json.dumps(record),encoding="utf-8")
            gate.return_value="numeric_gate_failed"
            with self.assertRaises(ValueError):load()
        from private_ngx_trial import BASE_NUMERIC_SCENES, BASE_DEFERRED_VISUAL_SCENES
        from coverage_campaign_audit import SCENES
        self.assertEqual(len(qualification_plan()),14)
        self.assertEqual([stage for stage,_ in qualification_plan()],["coverage_only"]*7+["jitter_only"]*7)
        self.assertEqual([scene for _,scene in qualification_plan()],list(BASE_NUMERIC_SCENES)*2)
        self.assertEqual(set(BASE_NUMERIC_SCENES)|set(BASE_DEFERRED_VISUAL_SCENES),
                         {scene for scene in SCENES if scene.startswith("base_")})
        self.assertEqual(set(BASE_DEFERRED_VISUAL_SCENES),{"base_menus_map","base_cinematics"})
        self.assertTrue(set(BASE_NUMERIC_SCENES).isdisjoint(BASE_DEFERRED_VISUAL_SCENES))
        self.assertTrue(all(scene.startswith("base_") for _,scene in qualification_plan()))

    def test_completed_pre_dlaa_evidence_requires_full_ordered_originals(self):
        from unittest.mock import patch
        from private_ngx_trial import load_pre_dlaa_evidence,qualification_plan,qualification_scope_fields,qualification_installation_binding
        import copy
        build=self.payload.resolve()
        source="a"*40
        identity={"source_commit":source}
        installation=qualification_installation_binding(self.folder.resolve())
        rows=[]
        for i,(stage,scene) in enumerate(qualification_plan()):
            sid=f"trial-{i+1:032x}"
            session=build/sid;session.mkdir()
            record={"schema":1,"scope":"private functional trial status only","source_commit":source,
                    "build_identity":identity,"mode":stage,"campaign_requested":scene,
                    "session_id":sid,"game_verified":False,"deployable":False}
            (session/"trial-report.json").write_text(json.dumps(record),encoding="utf-8")
            rows.append({"stage":stage,"scene":scene,"session_id":sid,"report":record,
                         "numeric_pass":True,"owner_visual_observation":"no_anomaly_reported"})
        saved=build/("pre-dlaa-qualification-"+"f"*32+".json")
        summary={**qualification_scope_fields(),"source_commit":source,"build_identity":identity,
                 "installation_binding":installation,"sessions":rows,"completed":True,
                 "stop_reason":"base_A61_A62_numeric_and_owner_observation_complete",
                 "game_verified":False,"deployable":False,"activation_allowed":False,"gpu_jitter_verified":False}
        def load(data,completed=True):
            saved.write_text(json.dumps(data),encoding="utf-8")
            return load_pre_dlaa_evidence(saved,build,source,identity,installation,completed=completed)
        with patch("private_ngx_trial.pre_dlaa_scene_gate",return_value=None) as gate:
            self.assertEqual(load(summary),rows)
            self.assertEqual(gate.call_count,14)
            for change in ("partial","reorder","duplicate","visual","paused","schema","identity"):
                bad=copy.deepcopy(summary)
                if change=="partial":bad["sessions"].pop()
                elif change=="reorder":bad["sessions"].reverse()
                elif change=="duplicate":bad["sessions"][-1]["session_id"]=bad["sessions"][0]["session_id"]
                elif change=="visual":bad["sessions"][-1]["owner_visual_observation"]="not_confirmed"
                elif change=="paused":bad["completed"]=False;bad["stop_reason"]="owner_paused_after_validated_scene"
                elif change=="schema":bad["schema"]=2
                elif change=="identity":bad["build_identity"]={}
                with self.assertRaises(ValueError):load(bad)
            with self.assertRaises(ValueError):load(summary,completed=False)
            gate.return_value="refused"
            with self.assertRaises(ValueError):load(summary)

    def test_base_functional_gate_requires_correlated_publication_and_clean_exit(self):
        import copy
        from unittest.mock import patch
        from private_ngx_trial import base_functional_gate
        def marker(name,pid=1):
            return f"{name} pid={pid} tid=2 value=0x00000000"
        markers=[marker(n) for n in ("native_geometry_submitted","native_dlaa_compose_submitted","native_dlaa_compose_present_join")]
        record={"mode":"projection","process_exit_code":0,"cleanup":{"retained":[],"removed":list(NAMES)},
                "application_crash_check":{"status":"no_matching_event","matching_events":0},
                "logs":{**self.projection_publication_log(),"trial.ngx-trial.log":markers,"trial.ngx-host.log":[marker("host_ngx_start_return")]}}
        with patch("private_ngx_trial.qualification_blockers",return_value={"status":"sampled","query_loss_mask":0,"raster_abort":False}),patch("private_ngx_trial.sustained_projection_publication",return_value=True) as sustained:
            self.assertIsNone(base_functional_gate(record))
            for change in ("missing","pid","sdk","suspend","resize_log","resize_invalid","rollback","crash","invalid","wrongmode","unordered","duplicate"):
                bad=copy.deepcopy(record)
                if change=="missing":bad["logs"]["trial.ngx-trial.log"].pop()
                elif change=="pid":bad["logs"]["trial.ngx-trial.log"][-1]=marker("native_dlaa_compose_present_join",3)
                elif change=="sdk":bad["logs"]["trial.ngx-host.log"]=[marker("host_qualification_no_sdk")]
                elif change=="suspend":bad["logs"]["trial.ngx-trial.log"].append(marker("fc4_ngx_trial_suspended_resize"))
                elif change=="resize_log":bad["logs"]["trial.ngx-resize.log"]=[]
                elif change=="resize_invalid":bad["invalid_logs"]=["trial.ngx-resize.log"]
                elif change=="rollback":bad["cleanup"]["retained"]=["d3d11.dll"]
                elif change=="crash":bad["application_crash_check"]["matching_events"]=1
                elif change=="invalid":bad["invalid_logs"]=["trial.ngx-camera-pair.log"]
                elif change=="wrongmode":bad["mode"]="jitter_only"
                elif change=="unordered":bad["logs"]["trial.ngx-trial.log"].reverse()
                elif change=="duplicate":bad["logs"]["trial.ngx-trial.log"].append(markers[0])
                self.assertIsNotNone(base_functional_gate(bad),change)
            sustained.return_value=False
            self.assertEqual(base_functional_gate(record),"sustained_projection_publication_missing")

    def test_base_functional_progress_must_be_physically_possible(self):
        from private_ngx_trial import base_functional_gate
        markers=[f"{name} pid=1 tid=2 value=0x00000000" for name in (
            "native_geometry_submitted","native_dlaa_compose_submitted","native_dlaa_compose_present_join")]
        record={"mode":"projection","process_exit_code":0,"cleanup":{"retained":[],"removed":list(NAMES)},
                "application_crash_check":{"status":"no_matching_event","matching_events":0},
                "logs":{"trial.ngx-trial.log":markers,
                        "trial.ngx-host.log":["host_ngx_start_return pid=1 tid=2 value=0x00000000"]}}
        def row(i,p,j,c,k):
            return (f"sample={i} present={p} present_join={j} compose_ok={c} jitter_ok={k}"
                    " geometry_rejected=0 history_discard=0 query_loss=0 query_blocked_samples=0 raster_abort=0")
        valid=[row(8+i,60*(i+1),20+60*i,20+60*i,100+300*i) for i in range(11)]
        record["logs"]["trial.ngx-progress.log"]=valid
        self.assertIsNone(base_functional_gate(record))
        # Even a later perfect 600-frame window cannot rehabilitate
        # earlier impossible evidence retained in the bounded ring.
        for first in (row(7,10,11,11,11),row(7,10,5,4,8),row(7,10,5,8,4),row(7,59,0,0,0)):
            record["logs"]["trial.ngx-progress.log"]=[first]+valid
            self.assertEqual(base_functional_gate(record),"functional_progress_invalid")
        # Ring order is not chronological order. Preserve valid gaps.
        record["logs"]["trial.ngx-progress.log"]=list(reversed([row(0,1,0,0,0)]+valid))
        self.assertIsNone(base_functional_gate(record))

    def test_resize_gate_requires_prior_projection_and_correlated_recovery(self):
        import copy
        from private_ngx_trial import base_resize_gate,base_functional_gate
        def marker(name,tid=2,value="00000000"):
            return f"{name} pid=1 tid={tid} value=0x{value}"
        names=("native_geometry_submitted","native_dlaa_compose_submitted","native_dlaa_compose_present_join")
        markers=[marker(n) for n in names]+[marker("fc4_ngx_trial_suspended_resize",value="00000001")]
        resize=[marker("native_resize_return"),marker("native_resize_60_selected_presents")]
        progress="sample=8 present=120 jitter_ok=12 compose_ok=1 present_join=1 query_loss=0 query_blocked_samples=0 raster_abort=0"
        record={"mode":"projection","process_exit_code":0,"cleanup":{"retained":[],"removed":list(NAMES)},
                "application_crash_check":{"status":"no_matching_event","matching_events":0},
                "logs":{"trial.ngx-trial.log":markers,"trial.ngx-host.log":[marker("host_ngx_start_return")],
                        "trial.ngx-resize.log":resize,"trial.ngx-progress.log":[progress]}}
        self.assertIsNone(base_resize_gate(record))
        self.assertIsNotNone(base_functional_gate(record))
        for change in ("before_join","before_geometry","wrong_owner","extra_suspend","activity","missing_return",
                       "wrong_hr","no_counters","impossible_jitter","query_loss","raster_abort","invalid","exit","rollback","crash","sdk"):
            bad=copy.deepcopy(record)
            logs=bad["logs"]
            if change=="before_join":logs["trial.ngx-trial.log"][-2:]=reversed(logs["trial.ngx-trial.log"][-2:])
            elif change=="before_geometry":logs["trial.ngx-trial.log"][:2]=reversed(logs["trial.ngx-trial.log"][:2])
            elif change=="wrong_owner":
                logs["trial.ngx-trial.log"][-1]=marker("fc4_ngx_trial_suspended_resize",3,"00000001")
                logs["trial.ngx-resize.log"]=[marker("native_resize_return",3),marker("native_resize_60_selected_presents",3)]
            elif change=="extra_suspend":logs["trial.ngx-trial.log"].append(marker("fc4_ngx_trial_suspended_extent",value="00000001"))
            elif change=="activity":logs["trial.ngx-resize.log"].append(marker("native_resize_temporal_attempt_after_suspend",value="00000001"))
            elif change=="missing_return":logs["trial.ngx-resize.log"].pop(0)
            elif change=="wrong_hr":logs["trial.ngx-resize.log"][0]=marker("native_resize_return",value="80004005")
            elif change=="no_counters":logs["trial.ngx-progress.log"]=[progress.replace("present_join=1","present_join=0")]
            elif change=="impossible_jitter":logs["trial.ngx-progress.log"]=[progress.replace("jitter_ok=12","jitter_ok=0")]
            elif change=="query_loss":logs["trial.ngx-progress.log"]=[progress.replace("query_loss=0","query_loss=1")]
            elif change=="raster_abort":logs["trial.ngx-progress.log"]=[progress.replace("raster_abort=0","raster_abort=1")]
            elif change=="invalid":bad["invalid_logs"]=["trial.ngx-resize.log"]
            elif change=="exit":bad["process_exit_code"]=1
            elif change=="rollback":bad["cleanup"]["retained"]=["d3d11.dll"]
            elif change=="crash":bad["application_crash_check"]["matching_events"]=1
            elif change=="sdk":logs["trial.ngx-host.log"]=[]
            self.assertIsNotNone(base_resize_gate(bad),change)

    def test_resize_handoff_revalidates_complete_functional_and_original_sessions(self):
        import copy
        from unittest.mock import patch
        from private_ngx_trial import load_base_functional_evidence,BASE_FUNCTIONAL_CHECKS
        build=self.payload.resolve()
        source="a"*40
        identity={"source_commit":source}
        installation="b"*64
        ids=["trial-"+f"{i:032x}" for i in range(15)]
        prior=[{"session_id":sid} for sid in ids[:-1]]
        record={"fixture":True}
        path=build/("base-functional-"+"c"*32+".json")
        saved={"schema":1,"scope":"private base A63 functional observation only","source_commit":source,
               "installation_binding":installation,"build_identity":identity,"completed":True,
               "stop_reason":"base_functional_numeric_and_owner_observation_complete",
               "pre_dlaa_report":"pre-dlaa-qualification-"+"d"*32+".json","pre_dlaa_session_ids":ids[:-1],
               "session":{"session_id":ids[-1],"numeric_pass":True,"report":record},
               "owner_visual_checks":{k:"no_anomaly_reported" for k,_ in BASE_FUNCTIONAL_CHECKS},
               **{k:False for k in ("game_verified","deployable","activation_allowed","dlc_verified","model_verified","gpu_jitter_verified")}}
        with patch("private_ngx_trial.load_pre_dlaa_evidence",return_value=prior) as pre,patch("private_ngx_trial.qualification_session_record",return_value=record) as raw,patch("private_ngx_trial.base_functional_gate",return_value=None) as gate:
            def load(data):
                path.write_text(json.dumps(data),encoding="utf-8")
                return load_base_functional_evidence(path,build,source,identity,installation)
            self.assertEqual(load(saved),ids)
            self.assertTrue(pre.call_args.kwargs["completed"])
            self.assertEqual(raw.call_args.args[1],ids[-1])
            for key,value in (("completed",False),("source_commit","e"*40),("installation_binding","wrong"),
                              ("pre_dlaa_report","../outside.json"),("pre_dlaa_session_ids",[]),("owner_visual_checks",{}),
                              ("deployable",True),("session",{"session_id":ids[0],"numeric_pass":True,"report":record}),
                              ("session",{"session_id":ids[-1],"numeric_pass":True,"report":{}})):
                bad=copy.deepcopy(saved);bad[key]=value
                with self.assertRaises(ValueError,msg=key):load(bad)
            gate.return_value="failed"
            with self.assertRaises(ValueError):load(saved)

    def test_resize_handoff_refuses_before_install_on_invalid_functional_evidence(self):
        from unittest.mock import patch
        from private_ngx_trial import run_base_resize_handoff
        with patch("private_ngx_trial.current_source_commit",return_value="a"*40),patch("private_ngx_trial.trial_build_identity",return_value=(None,None,{})),patch("private_ngx_trial.require_closed"),patch("private_ngx_trial.matching_names",return_value=set()),patch("private_ngx_trial.REQUIRED",{}),patch("private_ngx_trial.load_base_functional_evidence",side_effect=ValueError("incomplete")),patch("private_ngx_trial.run") as launch:
            with self.assertRaises(ValueError):
                run_base_resize_handoff(self.folder.resolve(),self.payload.resolve(),"guid",self.payload/"missing.json")
            launch.assert_not_called()
        report=json.loads(next(self.payload.glob("base-resize-*.json")).read_text())
        self.assertFalse(report["completed"])
        self.assertFalse(report["activation_allowed"])
        self.assertEqual(report["stop_reason"],"functional_evidence_refused")

    def test_functional_handoff_rejects_before_launch_if_evidence_incomplete(self):
        from unittest.mock import patch
        from private_ngx_trial import run_base_functional_handoff
        with patch("private_ngx_trial.current_source_commit",return_value="a"*40),patch("private_ngx_trial.trial_build_identity",return_value=(None,None,{})),patch("private_ngx_trial.require_closed"),patch("private_ngx_trial.matching_names",return_value=set()),patch("private_ngx_trial.REQUIRED",{}),patch("private_ngx_trial.load_pre_dlaa_evidence",side_effect=ValueError("incomplete")) as load,patch("private_ngx_trial.run") as launch:
            with self.assertRaises(ValueError):
                run_base_functional_handoff(self.folder.resolve(),self.payload.resolve(),"guid",self.payload/"missing.json")
            launch.assert_not_called()
            self.assertTrue(load.call_args.kwargs["completed"])
        report=json.loads(next(self.payload.glob("base-functional-*.json")).read_text())
        self.assertFalse(report["completed"])
        self.assertFalse(report["activation_allowed"])
        self.assertEqual(report["stop_reason"],"pre_dlaa_evidence_refused")

    def test_qualification_host_skips_sdk_and_texture_attachment(self):
        source=(Path(__file__).resolve().parents[1]/"private-ngx/ngx_proxy_host.cpp").read_text(encoding="utf-8")
        attach=source.split('HRESULT WINAPI FC4PrivateNgxAttach(',1)[1].split('HRESULT WINAPI FC4PrivateNgxDetach(',1)[0]
        branch=attach.split("if(host->qualificationOnly){",1)[1].split("NgxNativeOptions opts{}",1)[0]
        self.assertIn("FC4SetNativeDlaaCombinedRoute(",branch)
        self.assertIn("Host::qualificationCapture",branch)
        self.assertIn("Host::qualificationCompose",branch)
        self.assertIn("return hr;",branch)
        self.assertNotIn("ngx.start(",branch)
        self.assertNotIn("session.attachCombined(",branch)
        self.assertIn("qualificationOnly&&(!trial||sr||cfg->viewportTrial||cfg->unjitteredEvaluationOnly",attach)
        for name in ("qualificationCapture","qualificationCompose","qualificationWords"):
            body=source.split("HRESULT WINAPI "+name+"(",1)[1].split("}",1)[0]
            self.assertIn("return E_UNEXPECTED;",body)
        detach=source.split("HRESULT WINAPI FC4PrivateNgxDetach(",1)[1].split("bool FC4PrivateNgxHostRetained(",1)[0]
        self.assertLess(detach.index("FC4SetNativeDlaaCombinedRoute(nullptr"),detach.index("delete host"))
        self.assertIn("}else{\n        auto hr=host->session.detach(true)",detach)

    def test_callback_timing_observational_only(self):
        from private_ngx_trial import parse_callback_timing
        def row(phase,present=600,calls=512,samples=3,rejected=1,invalid=1,ticks=44,peak=30,pid=1):
            return f"callback phase={phase} present={present} hz=1000000 calls={calls} samples={samples} rejected={rejected} invalid={invalid} ticks={ticks} peak={peak} pid={pid} tid=2 value=0x00000000"
        pre=row("preflight")
        sub=row("submit",calls=0,samples=0,rejected=0,invalid=0,ticks=0,peak=0)
        result=parse_callback_timing([pre,sub])
        self.assertEqual(result["status"],"sampled_cpu_callback_wall_time")
        self.assertEqual(result["snapshots"][0]["mean_sample_us"],14.667)
        self.assertIsNone(result["snapshots"][1]["mean_sample_us"])
        self.assertFalse(result["gpu_time_verified"])
        self.assertTrue(result["includes_native_draw_on_submission"])
        for bad in ([pre],[pre,pre],[pre,sub.replace("pid=1","pid=2")],
                    [row("preflight",samples=4),sub],[row("preflight",peak=45),sub],
                    [pre,sub,row("preflight",1200,calls=128,samples=1,rejected=0,invalid=0,ticks=1,peak=1),row("submit",1200)]):
            self.assertEqual(parse_callback_timing(bad)["status"],"invalid_or_incomplete")
        # Cumulative elapsed/peak/rejected counters cannot increase without
        # a new valid sample, even when each standalone row looks plausible.
        for changed in (row("preflight",1200,ticks=45),
                        row("preflight",1200,rejected=2),
                        row("preflight",1200,peak=31)):
            self.assertEqual(parse_callback_timing([pre,sub,changed,row("submit",1200)])["status"],
                             "invalid_or_incomplete")
        valid=row("preflight",1200,calls=640,samples=4,ticks=79,peak=35)
        self.assertEqual(parse_callback_timing([pre,sub,valid,row("submit",1200)])["status"],
                         "sampled_cpu_callback_wall_time")
        self.assertEqual(parse_callback_timing(None)["status"],"unavailable")

    def test_qualification_blocker_diagnostics(self):
        from private_ngx_trial import qualification_blockers
        def row(sample,present,mask,blocked,abort):
            return f"sample={sample} present={present} query_loss={mask} query_blocked_samples={blocked} raster_abort={abort}"
        first=row(8,60,1,1,0);second=row(9,120,17,2,1)
        def parse(lines):
            return qualification_blockers({"logs":{"trial.ngx-progress.log":lines}})
        result=parse([second,first])
        self.assertEqual(result["query_loss_reasons"],["invalid_begin","opaque_command_list"])
        self.assertEqual(result["query_blocked_samples"],2)
        self.assertTrue(result["raster_abort"])
        for bad in (row(9,120,16,2,1),row(9,120,32,2,1),row(9,120,17,2,2),second+" partial"):
            self.assertEqual(parse([first,bad])["status"],"unavailable_or_invalid")
        self.assertEqual(parse(["sample=8 present=60"])["status"],"unavailable_or_invalid")

    def test_unsampled_fault_witness_refuses_qualification(self):
        from private_ngx_trial import qualification_blockers
        row="sample=20 present=780 query_loss=0 query_blocked_samples=0 raster_abort=0"
        record={"logs":{"trial.ngx-progress.log":[row]}}
        self.assertEqual(qualification_blockers(record)["status"],"sampled")
        for payload in ([],["partial"],["native_query_proof_lost pid=1 tid=2 value=0x00000010"],
                        ["native_shifted_raster_aborted pid=1 tid=2 value=0x00000001"]):
            record["logs"]["trial.ngx-fault.log"]=payload
            self.assertEqual(qualification_blockers(record)["status"],"fault_witness_or_invalid")
        del record["logs"]["trial.ngx-fault.log"]
        record["invalid_logs"]=["trial.ngx-fault.log"]
        self.assertEqual(qualification_blockers(record)["status"],"fault_witness_or_invalid")
        for i,data in enumerate((b"",b"torn",b"native_shifted_raster_aborted pid=1 tid=2 value=0x00000001\n",b"x"*8193)):
            session=self.payload/f"fault-{i}";session.mkdir()
            (session/"trial.ngx-progress.log").write_bytes((row+"\n").encode("ascii"))
            (session/"trial.ngx-fault.log").write_bytes(data)
            saved=json.loads(collect_trial_report(session,"a"*40,None).read_text())
            self.assertEqual(qualification_blockers(saved)["status"],"fault_witness_or_invalid")

    def test_direct_dlaa_launcher_uses_owned_sidecar_rollback(self):
        root=Path(__file__).resolve().parents[1]
        launcher=(root/'private-ngx/run_direct_dlaa.ps1').read_text(encoding='utf-8')
        removal=launcher.split("function Remove-Proxy",1)[1].split("if ($Uninstall)",1)[0]
        self.assertIn("direct_dlaa_sidecar.ps1",launcher)
        self.assertIn("$sidecarMarker =",launcher)
        self.assertIn("Write-FC4DirectDlaaSidecar",launcher)
        self.assertIn("Remove-FC4DirectDlaaSidecar",removal)
        self.assertLess(removal.index("Test-Path -LiteralPath $target"),removal.index("Remove-FC4DirectDlaaSidecar"))
        self.assertLess(removal.index("Remove-FC4DirectDlaaSidecar"),removal.index("Remove-Item -LiteralPath $marker -Force"))
        self.assertIn("Refusing to overwrite a pre-existing sidecar", (root/'private-ngx/direct_dlaa_sidecar.ps1').read_text(encoding='utf-8'))

    def test_fault_witness_is_recorded_at_observed_loss(self):
        hooks=(Path(__file__).resolve().parents[1]/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        begin=hooks.split("void STDMETHODCALLTYPE hookBegin(",1)[1].split("void STDMETHODCALLTYPE hookEnd(",1)[0]
        end=hooks.split("void STDMETHODCALLTYPE hookEnd(",1)[1].split("void STDMETHODCALLTYPE hookExecute(",1)[0]
        execute=hooks.split("void STDMETHODCALLTYPE hookExecute(",1)[1].split("\n}",1)[0]
        self.assertLess(begin.index("nativeQueries.lockSubmission()"),begin.index("nativeQueries.beginLocked(a,captureThread()?commandOrdinal:0)"))
        self.assertLess(begin.index("nativeQueries.beginLocked(a,captureThread()?commandOrdinal:0)"),begin.index("noteObservedQueryLoss();"))
        end_lock=end.index("nativeQueries.lockSubmission()")
        self.assertLess(end_lock,end.index("origEnd(c,a)",end_lock))
        self.assertLess(end.index("origEnd(c,a)"),end.index("nativeQueries.endLocked(a)"))
        self.assertLess(end.index("nativeQueries.endLocked(a)"),end.index("noteObservedQueryLoss();"))
        execute=self.active_hook_body(execute,"origExecute(c,list,restore)")
        self.assertLess(execute.index("nativeQueries.opaqueExecution()"),execute.index("noteObservedQueryLoss();"))
        self.assertLess(execute.index("noteObservedQueryLoss();"),execute.index("origExecute(c,list,restore)"))
        self.assertIn('if(mask)privateFaultTrace.event(L".ngx-fault.log",0,"native_query_proof_lost"',hooks)
        self.assertIn('privateFaultTrace.event(L".ngx-fault.log",1,"native_shifted_raster_aborted",S_FALSE);',hooks)

    def test_grouped_cancel(self):
        from unittest.mock import patch
        with patch('private_ngx_trial.current_source_commit',return_value='a'*40), \
             patch('private_ngx_trial.run',return_value=None) as launch:
            self.assertFalse(run_group(self.folder,self.payload,'guid'))
            self.assertEqual(launch.call_count,1)
        result=json.loads(next(self.payload.glob('group-*.json')).read_text())
        self.assertEqual(result['sessions'],[])
        self.assertFalse(result['completed'])

    def test_private_host_transfer_regression(self):
        # SDK-less CI cannot compile or execute the private host. Guard the
        # specific source-level ownership regression after unique_ptr::release.
        source = (Path(__file__).resolve().parents[1]/'private-ngx/ngx_proxy_host.cpp').read_text(encoding='utf-8')
        tail = source.split('host=next.release();',1)[1].split('}catch(...){return E_FAIL;}',1)[0]
        self.assertNotIn('next->',tail)
        self.assertNotIn('next.get()',tail)
        self.assertIn('opts.privateTrialStatus=trial;',tail)
        self.assertIn('} // next cannot be referenced after transferring ownership.',tail)

    def test_native_publication_cancellation_contract(self):
        source=(Path(__file__).resolve().parents[1]/"src/native_dlaa_session.cpp").read_text(encoding="utf-8")
        cancel=source.split("void cancelPending() noexcept {",1)[1].split("static void WINAPI cancel",1)[0]
        self.assertIn("pending=matrixInterval=cameraInterval=published=0;",cancel)
        self.assertIn("if(!executor.cancelHandoff(*session))cancelFault=true;",cancel)
        self.assertLess(cancel.index("if(callbackBusy){cancelRequested=true;return;}"),cancel.index("pending=matrixInterval=cameraInterval=published=0;"))
        self.assertIn("if(binding.cancelRequested)binding.cancelPending();",cancel)
        self.assertIn("session->invalidateHistory();",cancel)
        color=source.split("static HRESULT WINAPI privateColor",1)[1].split("NativeDlaaInstaller",1)[0]
        self.assertIn("nativePrivateColorCurrent(",color)
        self.assertIn("currentEvaluatedFrame(b->lastIndex)",color)
        capture=source.split("static HRESULT WINAPI capture",1)[1].split("static HRESULT WINAPI matrix",1)[0]
        self.assertIn("b->cancelPending();return E_INVALIDARG;",capture)
        self.assertIn("else b->cancelPending();",capture)
        self.assertIn("CallbackScope callbackScope(*b);",capture)
        self.assertLess(capture.index("if(b->cancelRequested)return E_ABORT;"),capture.index("b->executor.captureDuniaDepthMotion"))
        compose=source.split("static HRESULT WINAPI compose",1)[1].split("NativeDlaaSession::NativeDlaaSession()",1)[0]
        self.assertIn("CallbackScope callbackScope(*b);",compose)
        stage=compose.index("b->executor.stageDuniaSplitPostFx")
        publish=compose.index("b->executor.publishPostFx")
        self.assertIn("if(b->cancelRequested)return reject(E_ABORT);",compose[:stage])
        self.assertIn("if(b->cancelRequested||!b->session->currentEvaluatedFrame(index))return reject(E_ABORT);",compose[stage:publish])
        self.assertIn("if(b->cancelRequested||!b->session->currentEvaluatedFrame(index)){",compose[publish:])
        self.assertIn("return b->privateSrComposition?E_ABORT:FC4_NATIVE_SUBMITTED_CANCELLED;",compose[publish:])
        self.assertIn("return b->privateSrComposition?FC4_NATIVE_PRIVATE_COMPOSED:S_OK;",compose[publish:])
        detach=source.split("HRESULT NativeDlaaSession::detach(",1)[1]
        self.assertLess(detach.index("binding_->callbackBusy"),detach.index("binding_->combinedInstall"))
        self.assertIn("if(binding_->cancelFault)return E_UNEXPECTED;",detach)

    def test_cancelled_native_submission_never_confirms_history(self):
        root=Path(__file__).resolve().parents[1]
        probe=(root/'native-runtime/frame_surface_probe.cpp').read_text(encoding='utf-8')
        revoked=probe.split('if(outcome==FC4_NATIVE_SUBMITTED_CANCELLED&&!livePrivateComposition_){',1)[1].split('const bool submitted=',1)[0]
        self.assertIn('clearRoute();confirmLivePublication(false);',revoked)
        self.assertIn('return true;',revoked)
        self.assertNotIn('livePublishedAwaiting_=true',revoked)
        hooks=(root/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        cancelled=hooks.split('if(composeStatus==FC4_NATIVE_SUBMITTED_CANCELLED){',1)[1].split('if(!temporal.valid())',1)[0]
        for guard in ('geometryFault=true;','temporal.reject();','if(submitted&&publicationActivationSink)privateTrialComposed=true;','return submitted;'):
            self.assertIn(guard,cancelled)
        self.assertNotIn('trialHit(TS::diagnostic_compose)',cancelled)
        self.assertIn('const bool composedHistoryReady=captureThread()&&(!privateTrialComposed||liveDlaaRoute.completedNativePublication());',hooks)
        self.assertIn('const bool finalDiagnosticPresentWitness=(finalPresentWitness||safePrototypeTail)&&composedHistoryReady;',hooks)

    def test_ngx_parameter_observation_is_not_model_evidence(self):
        from private_ngx_trial import ngx_parameter_observation
        name="trial.ngx-contract.log"
        def marker(label,value=0,tid=2):
            return f"{label} pid=1 tid={tid} value=0x{value:08x}"
        create=marker("ngx_create_config mode=dlaa preset=13 rw=1920 rh=1080 ow=1920 oh=1080 flags=75")
        read=marker("ngx_preset_parameter_readback preset=13",1)
        evaluate=marker("ngx_eval_request rw=1920 rh=1080 exposure_texture=0 pre_exposure_unit=1 exposure_scale_unit=1 reset=1")
        def observe(lines,invalid=()):
            return ngx_parameter_observation({"logs":{name:lines},"invalid_logs":list(invalid)})
        self.assertEqual(ngx_parameter_observation({"logs":{}})["status"],"unavailable")
        self.assertEqual(observe([create])["status"],"create_config_observed")
        good=observe([create,read,evaluate])
        self.assertEqual(good["status"],"first_evaluation_request_observed")
        self.assertEqual(good["preset_readback"],"matches_request")
        self.assertEqual(good["render_extent"],[1920,1080])
        self.assertTrue(good["depth_inverted"])
        self.assertFalse(good["motion_jittered"])
        self.assertTrue(good["mv_low_res_flag"])
        self.assertEqual(good["motion_vector_layout"],"undilated_render_resolution")
        for key in ("model_verified","game_verified","strict_qualification_allowed"):
            self.assertFalse(good[key])
        self.assertEqual(observe([create,marker("ngx_preset_parameter_readback preset=11",1)])["preset_readback"],"differs_from_request")
        self.assertEqual(observe([create,marker("ngx_preset_parameter_readback preset=0",0xbad00001)])["preset_readback"],"unsupported_or_failed")
        quality=marker("ngx_create_config mode=quality preset=13 rw=1280 rh=720 ow=1920 oh=1080 flags=75")
        self.assertEqual(observe([quality,read])["mode"],"quality")
        for rows in ([create.replace("rw=1920","rw=1280"),read],
                     [quality.replace("flags=75","flags=73"),read],
                     [create.replace("flags=75","flags=67"),read],
                     [create.replace("flags=75","flags=79"),read],
                     [create.replace("flags=75","flags=11"),read],
                     [create.replace("preset=13","preset=11"),read],
                     [create,read.replace("tid=2","tid=3")],
                     [create,read,evaluate.replace("exposure_texture=0","exposure_texture=1")],
                     [create,read,evaluate.replace("reset=1","reset=0")],
                     [create,read,evaluate.replace("rh=1080","rh=720")],
                     [create,evaluate],[create,read,evaluate,""]):
            self.assertEqual(observe(rows)["status"],"invalid_evidence")
        self.assertEqual(observe([create,read],(name,))["status"],"invalid_evidence")
        (self.payload/name).write_bytes((create+"\n"+read+"\n"+evaluate).encode("ascii"))
        report=json.loads(collect_trial_report(self.payload,"a"*40,None).read_text())
        self.assertEqual(report["ngx_parameter_observation"]["status"],"invalid_evidence")
        self.assertFalse(report["game_verified"])

    def test_private_ngx_parameter_observation_wiring(self):
        source=(Path(__file__).resolve().parents[1]/"private-ngx/ngx_frame_session.cpp").read_text(encoding="utf-8")
        start=source.split("HRESULT NgxFrameSession::start(",1)[1].split("HRESULT NgxFrameSession::frameDelta(",1)[0]
        diagnostic=start.split("if(opts.privateTrialStatus){",1)[1].split("StateScope isolated;",1)[0]
        self.assertIn("NVSDK_NGX_Parameter_GetUI(p.params,dlaa?",diagnostic)
        self.assertNotIn("return reject",diagnostic)
        self.assertNotIn("NVSDK_NGX_Parameter_SetUI",diagnostic)
        self.assertLess(start.index("NVSDK_NGX_Parameter_SetUI(p.params"),start.index("NVSDK_NGX_Parameter_GetUI(p.params"))
        self.assertLess(start.index("NVSDK_NGX_Parameter_GetUI(p.params"),start.index("NGX_D3D11_CREATE_DLSS_EXT"))
        render=source.split("Reply NgxFrameSession::render(",1)[1].split("HRESULT NgxFrameSession::stop(",1)[0]
        self.assertLess(render.index("if(!h.save(h.user))"),render.index("if(p.options.privateTrialStatus&&!p.contractEvalNoted)"))
        self.assertLess(render.index("ngx_eval_request"),render.index("NGX_D3D11_EVALUATE_DLSS_EXT"))
        self.assertIn("p.contractEvalNoted=true;",render)

    def test_ngx_streamline_exclusion_at_start_and_evaluation(self):
        source = (Path(__file__).resolve().parents[1]/'private-ngx/ngx_frame_session.cpp').read_text(encoding='utf-8')
        predicate = source.split('bool streamlineLoaded() noexcept {',1)[1].split('}',1)[0]
        for name in ('sl.interposer.dll','sl.common.dll','sl.dlss.dll'):
            self.assertIn('GetModuleHandleW(L"'+name+'")',predicate)
        start = source.split('HRESULT NgxFrameSession::start(',1)[1].split('HRESULT NgxFrameSession::frameDelta(',1)[0]
        self.assertLess(start.index('streamlineLoaded()'),start.index('occupied.compare_exchange_strong'))
        render = source.split('Reply NgxFrameSession::render(',1)[1].split('HRESULT NgxFrameSession::stop(',1)[0]
        self.assertLess(render.index('streamlineLoaded()'),render.index('if(!h.save(h.user))'))
        self.assertLess(render.index('streamlineLoaded()'),render.index('NGX_D3D11_EVALUATE_DLSS_EXT'))
        conflict = render.split('||streamlineLoaded()){',1)[1].split('}',1)[0]
        self.assertIn('p.failed=true;return reject(',conflict)

    def test_ngx_missing_fallback_invalidates_only_on_owner(self):
        source = (Path(__file__).resolve().parents[1]/'private-ngx/ngx_frame_session.cpp').read_text(encoding='utf-8')
        render = source.split('Reply NgxFrameSession::render(',1)[1].split('HRESULT NgxFrameSession::stop(',1)[0]
        self.assertLess(render.index('if(!p.owns())return failure('),
                        render.index('if(!h.native){invalidateHistory();return failure('))
        self.assertLess(render.index('if(!h.native){invalidateHistory();return failure('),
                        render.index('NGX_D3D11_EVALUATE_DLSS_EXT'))

    def test_private_ngx_reentrant_call_boundaries(self):
        root=Path(__file__).resolve().parents[1]
        backend=(root/'private-ngx/ngx_frame_session.cpp').read_text(encoding='utf-8')
        start=backend.split('HRESULT NgxFrameSession::start(',1)[1].split('HRESULT NgxFrameSession::frameDelta(',1)[0]
        render=backend.split('Reply NgxFrameSession::render(',1)[1].split('HRESULT NgxFrameSession::stop(',1)[0]
        stop=backend.split('HRESULT NgxFrameSession::stop(',1)[1]
        for section,operation in ((start,'NVSDK_NGX_D3D11_Init_with_ProjectID'),(render,'h.native(h.user)'),(stop,'NVSDK_NGX_D3D11_ReleaseFeature')):
            self.assertLess(section.index('NgxCallGate::Scope operation(p.call)'),section.index(operation))
        self.assertLess(render.index('if(!operation)return failure("NGX reentrant evaluation")'),render.index('h.native(h.user)'))
        self.assertLess(render.index('if(p.call.cancelled()){h.restore(h.user);'),render.index('NGX_D3D11_EVALUATE_DLSS_EXT'))
        self.assertLess(render.index('const auto result=NGX_D3D11_EVALUATE_DLSS_EXT'),render.index('if(p.call.cancelled())return reject(failure("NGX cancelled after evaluation"))'))
        self.assertLess(render.index('if(p.call.cancelled())return reject(failure("NGX cancelled after evaluation"))'),render.index('if(!h.publish(h.user))'))
        self.assertIn('p.reset=p.call.cancelled();return {Outcome::rendered};',render)
        self.assertIn('p.call.invalidate();p.reset=true;p.deltaReady=false;',backend)
        self.assertIn('p.owns()&&!p.call.busy()&&p.prepared',backend)
        host=(root/'private-ngx/ngx_proxy_host.cpp').read_text(encoding='utf-8')
        attach=host.split('HRESULT WINAPI FC4PrivateNgxAttach(',1)[1].split('HRESULT WINAPI FC4PrivateNgxDetach(',1)[0]
        detach=host.split('HRESULT WINAPI FC4PrivateNgxDetach(',1)[1].split('bool FC4PrivateNgxHostRetained',1)[0]
        self.assertLess(attach.index('Scope lifecycle(hostLifecycle)'),attach.index('host=next.release()'))
        self.assertLess(detach.index('Scope lifecycle(hostLifecycle)'),detach.index('host->session.detach(true)'))
        self.assertLess(detach.index('Scope lifecycle(hostLifecycle)'),detach.index('delete host'))
        self.assertIn('thread_local fc4::NgxCallGate hostLifecycle;',host)

    def test_quality_prepare_only_boundary(self):
        root = Path(__file__).resolve().parents[1]
        source = (root/'private-ngx/ngx_proxy_host.cpp').read_text(encoding='utf-8')
        backend = (root/'private-ngx/ngx_frame_session.cpp').read_text(encoding='utf-8')
        branch = source.split('    if(quality){\n        fc4::NgxCallGate::Scope lifecycle(hostLifecycle);if(!lifecycle)return E_UNEXPECTED;\n        // Prepare only.',1)[1].split('    fc4::PrivateNgxHostConfig cfg{};',1)[0]
        self.assertIn('FC4ReadSelectedQualityGeometry(&observed)',branch)
        self.assertIn('opts.expectedRenderWidth=observed.renderWidth',branch)
        self.assertIn('opts.mode=QualityMode::quality',branch)
        self.assertLess(branch.index('if(hr!=S_OK||!autoTrial.qualityEvaluationOnly)return hr;'),
                        branch.index('session.attachCombined('))
        self.assertIn('host->unjitteredEvaluationOnly=true;',branch)
        self.assertNotIn('jitter.initialize(',branch)
        self.assertLess(backend.index('opts.expectedRenderWidth!=w'),backend.index('NVSDK_NGX_D3D11_AllocateParameters'))
        self.assertLess(backend.index('opts.expectedRenderWidth!=w'),backend.index('NGX_D3D11_CREATE_DLSS_EXT'))

    def test_explicit_dlaa_and_sr_share_isolated_camera_and_result(self):
        root = Path(__file__).resolve().parents[1]
        hooks = (root/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        session = (root/'src/native_dlaa_session.cpp').read_text(encoding='utf-8')
        self.assertIn('geometry->viewportTrial==TRUE||geometry->unjitteredEvaluationOnly==TRUE,', hooks)
        self.assertIn('geometry->privateSrComposition==TRUE,geometry->unjitteredEvaluationOnly==TRUE,diagnostic&&fc4native::privatePrototypeLiveBuilt());', hooks)
        self.assertIn('if(b->viewportTrial||b->unjitteredEvaluationOnly){', session)
        self.assertIn('nativeDlaaIsolatedResult(publicationReady,b->unjitteredEvaluationOnly)', session)
        self.assertIn('if(b->unjitteredEvaluationOnly&&!b->isolatedBudget.canCaptureIsolatedSr())return S_FALSE;', session)
        branch = hooks.split('else if(!combinedCallbacks.unjitteredEvaluationOnly){', 1)[1].split('if(!prior&&geometryWarmup.armed())', 1)[0]
        self.assertIn('geometryWarmup.presentExperimental(exactGeometryPublication,privateTrialEvaluated,', branch)
        self.assertIn('privateTrialComposed,combinedCallbacks.viewportTrial==TRUE);', branch)
        warmup = (root/'native-runtime/native_geometry_warmup.hpp').read_text(encoding='utf-8')
        self.assertIn('if(viewport)presentViewport(covered,evaluated,composed);',warmup)
        self.assertIn('else present(covered,composed);',warmup)
        self.assertIn('exactGeometryPublication=fc4native::nativeGeometryPublicationVerified(covered,selectedDepthBeforePresent,rejectedBeforePresent,\n                queryClearBeforePresent,finalPresentWitness)&&composedHistoryReady;', hooks)
        self.assertIn('const auto queryBeginBeforePresent=captureThread()&&nativeUploadEnabled?nativeQueries.beginEpoch():0;\n    const bool queryClearBeforePresent=captureThread()&&(!nativeUploadEnabled||nativeQueries.clear());',hooks)
        self.assertIn('presentTailWitness=nullptr;\n    presentMutationWitness=nullptr;',hooks)
        post_present=hooks.split('const auto hr=origPresent(chain,interval,flags);',1)[1]
        self.assertLess(post_present.index('presentMutationWitness=nullptr;'),post_present.index('if(privateTerminalBypass()){inside=false;return hr;}'))
        self.assertLess(post_present.index('if(privateTerminalBypass()){inside=false;return hr;}'),post_present.index('const bool queryClearAfterPresent=captureThread()&&(!nativeUploadEnabled||nativeQueries.clearSince(queryBeginBeforePresent));'))
        self.assertIn('queryClearBeforePresent&&finalPresentWitness);',hooks)
        self.assertIn('nativeGeometryPublicationVerified(coveredBeforePresent,selectedDepthBeforePresent,rejectedBeforePresent,\n                queryClearBeforePresent,finalPresentWitness)',hooks)
        self.assertIn('const bool retainHistory=joined&&exactGeometryPublication;', hooks)
        self.assertIn('if(retainHistory){trialHit(TS::present_join);', hooks)
        self.assertNotIn('if(joined){trialHit(TS::present_join);', hooks)

    def active_hook_body(self, body, native_call):
        # The sticky terminal branch forwards and returns before any active
        # observers. Check that exact early branch, then keep the existing
        # active-path ordering and single-call assertions independently.
        signature, separator, code = body.partition(") noexcept {\n")
        self.assertTrue(separator)
        expected = "    if(privateTerminalBypass())return " + native_call + ";\n"
        self.assertTrue(code.startswith(expected))
        return code[len(expected):]

    def test_observed_gpu_queries_block_private_extra_commands(self):
        root = Path(__file__).resolve().parents[1]
        hooks = (root/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        begin = hooks.split('void STDMETHODCALLTYPE hookBegin(',1)[1].split('void STDMETHODCALLTYPE hookEnd(',1)[0]
        end = hooks.split('void STDMETHODCALLTYPE hookEnd(',1)[1].split('void STDMETHODCALLTYPE hookExecute(',1)[0]
        begin=self.active_hook_body(begin,"origBegin(c,a)")
        end=self.active_hook_body(end,"origEnd(c,a)")
        self.assertEqual(begin.count("origBegin(c,a)"),1)
        self.assertEqual(end.count("origEnd(c,a)"),1)
        self.assertLess(begin.index('nativeQueries.lockSubmission()'),begin.index('nativeQueries.beginLocked(a,captureThread()?commandOrdinal:0)'))
        self.assertLess(begin.index('nativeQueries.beginLocked(a,captureThread()?commandOrdinal:0)'),begin.index('origBegin(c,a)'))
        self.assertLess(end.index('nativeQueries.lockSubmission()'),end.index('origEnd(c,a)'))
        self.assertLess(end.index('origEnd(c,a)'),end.index('nativeQueries.endLocked(a)'))
        self.assertIn('queryObserverEnabled&&c==context.Get()&&!overlayInternal',begin)
        self.assertIn('queryObserverEnabled&&c==context.Get()&&!overlayInternal',end)
        self.assertIn('else if(!nativeUploadEnabled||nativeQueries.clear())',hooks)
        self.assertIn('if(!querySafe&&!queryWait){',hooks)
        self.assertIn('if(!querySafe||!liveDlaaRoute.wantsPixel())',hooks)
        self.assertIn('safeReplacement?privateSrPublisher.replace',hooks)
        self.assertEqual(hooks.count('nativeQueries.reset()'),1)
        self.assertIn('const UINT slots[]{58,27,28};',hooks)
        self.assertIn('queryObserverEnabled=nativeUploadEnabled||hdrQueryGuardEnabled;',hooks)
        self.assertIn('const UINT slots[]{46,47,48,38,39,40,42,50,51,52,57,53};',hooks)

    def test_raster_identity_prepared_before_callback_and_committed_after(self):
        root = Path(__file__).resolve().parents[1]
        hooks = (root/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        viewport = hooks.split('bool nativeViewportDraw(',1)[1].split('bool nativeGeometryDraw(',1)[0]
        projection = hooks.split('bool nativeGeometryDraw(',1)[1].split('void STDMETHODCALLTYPE hookDraw(',1)[0]
        for body in (viewport,projection):
            self.assertLess(body.index('geometryFrame.prepareRaster('),body.index('geometryCallbacks.apply('))
            self.assertLess(body.index('submit.apply('),body.rindex('geometryFrame.commitRaster(prepared)'))
            self.assertIn('trialHit(committed?TS::jitter_ok:TS::jitter_rejected)',body)
            self.assertNotIn('late||geometryFrame.admit(',body)

    def test_query_raster_refusal_is_sticky_before_callbacks(self):
        root = Path(__file__).resolve().parents[1]
        hooks = (root/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        viewport = hooks.split('bool nativeViewportDraw(',1)[1].split('bool nativeGeometryDraw(',1)[0]
        projection = hooks.split('bool nativeGeometryDraw(',1)[1].split('void STDMETHODCALLTYPE hookDraw(',1)[0]
        check = 'geometryFrame.requireRasterBoundary(nativeQueries.clear())'
        self.assertLess(viewport.index('ViewportPassRole::nativeOverlay'),viewport.index(check))
        self.assertLess(viewport.index(check),viewport.index('geometryCallbacks.apply('))
        self.assertLess(projection.index('projectionNativeNonwriter('),projection.index(check))
        self.assertLess(projection.index(check),projection.index('geometryCallbacks.apply('))
        for body in (viewport,projection):
            self.assertIn('liveDlaaRoute.validatePendingGeometry(false);return false;',body)

    def test_failed_shifted_interval_disables_private_raster_and_evaluation(self):
        root = Path(__file__).resolve().parents[1]
        hooks = (root/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        self.assertEqual(hooks.count('geometryWarmup.noteExperimentalSubmission(issued)'),2)
        self.assertIn('return privateCoverageOnly||privateJitterOnly||geometryWarmup.experimentalFailed();',hooks)
        self.assertIn('!geometryReady||geometryFault||geometryWarmup.experimentalFailed()',hooks)
        self.assertIn('geometryWarmup.presentExperimental(exactGeometryPublication,privateTrialEvaluated,',hooks)
        self.assertIn('!failed&&geometryWarmup.experimentalFailed()',hooks)

    def test_prototype_scene_writer_requires_positive_structural_provenance(self):
        root=Path(__file__).resolve().parents[1]
        host=(root/'private-ngx/ngx_proxy_host.cpp').read_text(encoding='utf-8')
        provide=host.split('static HRESULT WINAPI provide(',1)[1]
        self.assertIn('fc4native::privatePrototypeLiveBuilt(),host.permissiveDiagnostic,host.admit!=nullptr,',provide)
        self.assertIn('w.interval==interval&&((privateViewport||prototypeWriter)?fc4native::structuralSceneWriterCandidate(w):',provide)
        self.assertIn('fc4native::archivedSceneWriterCandidate(w)',provide)
        self.assertIn('writerRead==S_OK&&writerCandidate(writer)',provide)
        self.assertIn('if(!nativeDlaaSceneWriterAllowed(isolated,acceptsArchivedNativeTrial(host.trialAssumptions),false))',provide)
        self.assertIn('FC4ReadNativeSceneWriter(c,&after)!=S_OK||after.ordinal!=writer.ordinal',provide)
        self.assertIn('!writerCandidate(after)||std::memcmp(after.pixelSha256,writer.pixelSha256,65)!=0',provide)
        self.assertIn('e->privateSceneWriterUnverified=!writerReady;',provide)
        self.assertIn('compose_scene_writer_unavailable',provide)
        self.assertIn('compose_scene_writer_structural_rejected',provide)

    def test_prototype_scene_writer_recording_matches_host_policy(self):
        root=Path(__file__).resolve().parents[1]
        hooks=(root/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        writer=hooks.split('void recordSceneDraw(',1)[1].split('void recordSceneCompute(',1)[0]
        self.assertIn('const bool diagnostic=privatePermissiveDiagnostic&&publicationActivationSink;',writer)
        self.assertIn('const bool prototypeWriter=diagnostic&&fc4native::privatePrototypeLiveBuilt();',writer)
        self.assertIn('const bool structuralWriter=shared||prototypeWriter;',writer)
        self.assertIn('if((structuralWriter&&sha[0]&&(count==3||count==4))',writer)
        self.assertIn('||(structuralWriter&&writer.pixelSha256[0]&&(count==3||count==4))||',writer)
        self.assertIn('structuralWriter?outputs.sceneSlotZeroCandidate(writers):',writer)
        self.assertIn('diagnostic?outputs.singleSceneSlotZeroCandidate(writers):writers==1;',writer)
        self.assertIn('relevant&&direct&&!depth&&!outputUav&&index==0&&slotZeroCandidate&&',writer)
        self.assertIn('sceneWriterRasterState(c,geometryWidth,geometryHeight,count,start,viewportZeroVerified,\n                prototypeNativeColor,&writerRefusal)',writer)
        self.assertIn('prototypeNativeColor=prototypeWriter&&vs&&',writer)
        self.assertIn('std::string_view(sha.data(),64)==fc4native::archivedFp16Writer&&',writer)
        self.assertIn('f70075b127d7976d4f79d18075f53c316064699e7fe072e9ce29aff8b04a0a69',writer)
        self.assertIn('outputs.colorSlots!=fc4native::unknownPixelColorSlots&&outputs.writes(0,true)',writer)
        self.assertIn('recordSceneResource(resource.Get(),direct?&writer:nullptr);',writer)

    def test_prototype_route_diagnostics_collected(self):
        for name in ('trial.ngx-route.log','trial.ngx-camera-selection.log'):
            (self.payload/name).write_bytes(b'diagnostic_test pid=1 tid=2 value=0x8000ffff\n')
        report=json.loads(collect_trial_report(self.payload,'a'*40,None,mode='permissive_diagnostic').read_text())
        for name in ('trial.ngx-route.log','trial.ngx-camera-selection.log'):
            self.assertEqual(report['logs'][name],['diagnostic_test pid=1 tid=2 value=0x8000ffff'])
        self.assertFalse(report['game_verified'])
        self.assertFalse(report['strict_qualification_allowed'])

    def test_prototype_late_depth_requires_fresh_private_copy(self):
        root=Path(__file__).resolve().parents[1]
        hooks=(root/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        probe=(root/'native-runtime/frame_surface_probe.cpp').read_text(encoding='utf-8')
        session=(root/'src/native_dlaa_session.cpp').read_text(encoding='utf-8')
        executor=(root/'src/d3d11_frame.cpp').read_text(encoding='utf-8')
        draw=hooks.split('const bool composeAttempt=trialCompose&&priorStage==3;',1)[1].split('const bool submitted=liveDlaaRoute.liveDraw(',1)[0]
        self.assertIn('temporal.valid()?liveDlaaRoute.refreshPrototypeLateDepth(c,commandOrdinal)',draw)
        self.assertIn('if(refreshed!=S_OK||!temporal.valid())',draw)
        self.assertIn('prototypeLateDepthDirty()||!unpredicated()',probe)
        self.assertIn('live_.capture(live_.user,c,interval_,lateDepthUav_.Get(),nullptr)',probe)
        self.assertIn('!motion&&b->permissiveDiagnostic&&fc4native::privatePrototypeLiveBuilt()',session)
        self.assertIn('p.depthRefreshed&&!(incoming&&incoming->cameraOnly)',executor)

    def test_pending_geometry_refusal_precedes_temporal_work(self):
        root = Path(__file__).resolve().parents[1]
        hooks = (root/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        draw = hooks.split('bool nativeDlaaDraw(',1)[1].split('bool sceneGeometryDepthExtent(',1)[0]
        self.assertIn('const bool valid=geometryReady&&!geometryFault&&!geometryWarmup.experimentalFailed()&&geometryFrame.ready()&&', draw)
        self.assertLess(draw.index('liveDlaaRoute.validatePendingGeometry(valid);'), draw.index('if(n!=4||start)'))
        self.assertLess(draw.index('if(!querySafe&&!queryWait){'),draw.index('pendingRefusal(queryRoutePass?"query_route_pass":"query")'))
        self.assertLess(draw.index('pendingRefusal(queryRoutePass?"query_route_pass":"query")'),draw.index('liveDlaaRoute.validatePendingGeometry(false);'))
        wait=draw.split('const bool queryWaitCandidate=',1)[1].split('if(!querySafe&&!queryWait){',1)[0]
        for required in ('privatePrototypeLiveBuilt()', 'geometryFrame.diagnosticReady()', 'nativeQueries.knownActive()', 'liveDlaaRoute.canAwaitLiveCompose(commandOrdinal)', 'liveDlaaRoute.liveInterval()==geometryInterval', 'FrameSurfaceProbe::composeShader', 'PassTrace::singleSampleBlit', 'FrameSurfaceProbe::motionShader', 'FrameSurfaceProbe::copyShader'):
            self.assertIn(required,wait)
        self.assertLess(draw.index('if(!querySafe||!liveDlaaRoute.wantsPixel())'),draw.index('const bool submitted=liveDlaaRoute.liveDraw('))
        self.assertIn('if(querySafe&&!privateNoEvaluation()&&livePublication.ready()&&liveDlaaRoute.wantsPixel())',draw)
        self.assertLess(draw.index('pendingRefusal("geometry")'),draw.index('liveDlaaRoute.validatePendingGeometry(valid);'))
        self.assertIn('diagnostic_pending_lost_%s',draw)
        self.assertIn('rejected=%u first=%u',draw)
        self.assertIn('unsigned(geometryFrame.firstRefusal())',draw)
        self.assertIn('geometryFrame.reject();\n        liveDlaaRoute.validatePendingGeometry(false);', draw)
        self.assertLess(draw.index('liveDlaaRoute.validatePendingGeometry(false);'), draw.index('const auto priorStage='))

    def test_present_combined_state_requires_render_owner(self):
        root = Path(__file__).resolve().parents[1]
        hooks = (root/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        present = hooks.split('HRESULT STDMETHODCALLTYPE hookPresent(', 1)[1].split('bool installPresent()', 1)[0]
        # Source-level wiring regression; WARP cannot prove the absence of races.
        self.assertIn('const bool alternate=captureThread()&&!independent&&combinedGeometry&&publicationActivationSink&&', present)
        self.assertIn('if(captureThread()&&publicationActivationSink&&liveDlaaActive.load())', present)
        self.assertIn('if(captureThread()&&combinedGeometry&&publicationActivationSink&&liveDlaaActive.load()&&chain==captureChain()&&ordinary)', present)
        # A foreign Present can overlap combined-route attachment. The
        # post-call mirror refresh must test ownership before mode state.
        refresh=present.split('// A native-only prototype boundary',1)[1].split('expireUploads(); // refresh mirrors only',1)[0]
        self.assertIn('if(!ignoreBoundary&&captureThread()&&eligible&&privatePermissiveDiagnostic&&fc4native::privatePrototypeLiveBuilt()&&',refresh)
        self.assertIn('hr==S_OK&&stableSelected&&queryClearBeforePresent&&queryClearAtReturn&&',refresh)
        self.assertNotIn('const bool alternate=!independent&&combinedGeometry', present)
        self.assertNotIn('if(combinedGeometry&&publicationActivationSink&&liveDlaaActive.load()&&captureThread()', present)

    def test_opaque_command_list_invalidates_without_fake_present(self):
        root = Path(__file__).resolve().parents[1]
        hooks = (root/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        execute = hooks.split('void STDMETHODCALLTYPE hookExecute(', 1)[1].split('void opaqueViewWrite(', 1)[0]
        execute=self.active_hook_body(execute,"origExecute(c,list,restore)")
        self.assertEqual(execute.count("origExecute(c,list,restore)"),1)
        self.assertIn('if(active.load()&&queryObserverEnabled&&c==context.Get()&&!overlayInternal){',execute)
        self.assertLess(execute.index('nativeQueries.opaqueExecution()'),execute.index('noteObservedQueryLoss()'))
        self.assertLess(execute.index('noteObservedQueryLoss()'),execute.index('origExecute(c,list,restore)'))
        self.assertIn('if(active.load()&&nativeUploadEnabled){nativeUploadMirror.boundary();',execute)
        for marker in ('nativeQueries.opaqueExecution()', 'noteObservedQueryLoss()', 'geometryFrame.reject()', 'liveDlaaRoute.invalidateLiveInterval()', 'livePublication.invalidateInterval()', 'privateSrPublisher.boundary()'):
            self.assertLess(execute.index(marker), execute.index('origExecute(c,list,restore)'))
        self.assertNotIn('liveDlaaRoute.boundary()', execute)
        self.assertNotIn('livePublication.present(', execute)
        self.assertIn('liveDlaaActive.load()&&!insideDraw&&!overlayInternal', execute)

    def test_start_rollback_tracks_ownership_separately(self):
        root = Path(__file__).resolve().parents[1]
        hooks = (root/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        bridge = (root/'native-runtime/bootstrap.cpp').read_text(encoding='utf-8')
        start = hooks.split('BOOL WINAPI FC4StartTracked(', 1)[1].split('BOOL WINAPI FC4Start(', 1)[0]
        self.assertLess(start.index('*retained=FALSE;'), start.index('if(initialized'))
        self.assertLess(start.index('if(MH_Initialize()!=MH_OK)return FALSE;'), start.index('*retained=TRUE;'))
        self.assertIn('if(cleanup())*retained=FALSE;', start)
        self.assertNotIn('cleanup();return FALSE;', start)
        self.assertNotIn('MH_Uninitialize();return FALSE;', start)
        self.assertIn('early.nativeHooks=retained!=FALSE;\n        if(!started)', bridge)
        self.assertIn('if(bridgeNativeHooks&&!FC4Stop())return FALSE;', bridge)

    def test_proxy_and_minimal_start_retain_cleanup_ownership(self):
        root = Path(__file__).resolve().parents[1]
        hooks = (root/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        proxy = (root/'native-runtime/proxy.cpp').read_text(encoding='utf-8')
        start = hooks.split('BOOL WINAPI FC4StartPresentationOnlyTracked(', 1)[1].split('BOOL WINAPI FC4StartPresentationOnly(', 1)[0]
        self.assertLess(start.index('*retained=FALSE;'), start.index('if(initialized'))
        self.assertLess(start.index('if(MH_Initialize()!=MH_OK)return FALSE;'), start.index('*retained=TRUE;'))
        self.assertIn('if(cleanup())*retained=FALSE;', start)
        self.assertIn('privateDiscoveryArmed=retained!=FALSE;\n    if(!started)return E_FAIL;', proxy)
        self.assertIn('if(privateDiscoveryArmed)return FALSE;', proxy)
        cleanup = hooks.split('bool cleanup() noexcept {', 1)[1].split('extern "C" void WINAPI FC4RecordStartupCreation', 1)[0]
        self.assertLess(cleanup.index('MH_Uninitialize()!=MH_OK'), cleanup.index('passTrace.boundary();discoveryTrace.boundary();lateTrace.boundary();'))

    def test_resize_observation_requires_ordered_correlated_witness(self):
        from private_ngx_trial import resize_observation
        import copy
        name="trial.ngx-resize.log"
        record={"logs":{"trial.ngx-trial.log":["fc4_ngx_trial_suspended_resize pid=1 tid=2 value=0x00000001"],
                        name:["native_resize_return pid=1 tid=2 value=0x00000000",
                              "native_resize_60_selected_presents pid=1 tid=2 value=0x00000000"]}}
        self.assertEqual(resize_observation(record)["status"],"resize_return_and_selected_presents_observed")
        for change in ("reverse","wrong_tid","failed_return","missing_suspend","duplicate","torn","invalid","activity","null"):
            bad=copy.deepcopy(record)
            if change=="reverse":bad["logs"][name].reverse()
            elif change=="wrong_tid":bad["logs"][name][1]=bad["logs"][name][1].replace("tid=2","tid=3")
            elif change=="failed_return":bad["logs"][name][0]=bad["logs"][name][0].replace("0x00000000","0x80004005")
            elif change=="missing_suspend":bad["logs"]["trial.ngx-trial.log"]=[]
            elif change=="duplicate":bad["logs"][name].append(bad["logs"][name][-1])
            elif change=="torn":bad["logs"][name].append("")
            elif change=="invalid":bad["invalid_logs"]=[name]
            elif change=="activity":bad["logs"][name].append("native_resize_temporal_attempt_after_suspend pid=1 tid=2 value=0x00000001")
            elif change=="null":bad["logs"][name]=None
            self.assertEqual(resize_observation(bad)["status"],"invalid",change)
        record["logs"][name].pop()
        record["logs"][name][0]=record["logs"][name][0].replace("0x00000000","0x80004005")
        self.assertEqual(resize_observation(record),{"status":"resize_return_observed","hresult":"0x80004005","selected_present_witness":False})
        del record["logs"][name]
        self.assertEqual(resize_observation(record)["status"],"unavailable")

    def test_device_loss_and_resize_invalidate_without_fake_frame(self):
        root = Path(__file__).resolve().parents[1]
        hooks = (root/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        lost = hooks.split('void suspendLostDevice(', 1)[1].split('HRESULT STDMETHODCALLTYPE hookPrivateResizeBuffers(', 1)[0]
        self.assertLess(lost.index('terminalDeviceFailure(hr)'), lost.index('samePresentDevice(chain,device.Get())'))
        self.assertLess(lost.index('samePresentDevice(chain,device.Get())'), lost.index('contextConflict.store(true)'))
        self.assertLess(lost.index('captureThread()&&!insideDraw&&!overlayInternal'), lost.index('liveDlaaRoute.invalidateLiveInterval()'))
        resize = hooks.split('bool suspendPrivateResize(', 1)[1].split('HRESULT STDMETHODCALLTYPE hookPrivateResizeBuffers(', 1)[0]
        self.assertIn('privateResizeGuard.suspend(chain)', resize)
        self.assertIn('liveDlaaRoute.invalidateLiveInterval()', resize)
        self.assertNotIn('liveDlaaRoute.boundary()', resize)
        # Sticky device/resize state remains active; terminal mode never
        # reenters optional host cancellation, warmup reset or recovery witness.
        self.assertLess(lost.index('privateResizeGuard.suspend(selected)'),lost.index('if(!privateTerminalBypass()&&captureThread()'))
        self.assertLess(lost.index('if(!privateTerminalBypass()&&captureThread()'),lost.index('liveDlaaRoute.invalidateLiveInterval()'))
        self.assertLess(resize.index('privateResizeGuard.suspend(chain)'),resize.index('if(!privateTerminalBypass()&&captureThread()'))
        self.assertLess(resize.index('if(!privateTerminalBypass()&&captureThread()'),resize.index('liveDlaaRoute.invalidateLiveInterval()'))
        self.assertIn('if(!privateTerminalBypass()&&ownerBefore&&captureThread()',resize)
        reentrant=resize.split('privatePermissiveDiagnostic&&presentMutationWitness){',1)[1].split('}else if',1)[0]
        self.assertIn('presentMutationWitness->observe(false)',reentrant)
        self.assertIn('presentTailWitness->observe(PresentTail::other)',reentrant)
        self.assertIn('presentComposedHold->retireForResize(insideDraw,overlayInternal)',reentrant)
        self.assertNotIn('geometryWarmup.reset()',reentrant)
        self.assertNotIn('invalidateLiveInterval()',reentrant)
        self.assertIn('!(fc4native::privatePrototypeLiveBuilt()&&privatePermissiveDiagnostic&&presentMutationWitness)',lost)
        for name in ('ResizeBuffers','ResizeBuffers1'):
            body=hooks.split('HRESULT STDMETHODCALLTYPE hookPrivate'+name+'(',1)[1].split('return hr;',1)[0]
            self.assertLess(body.index('suspendPrivateResize(chain)'),body.index('orig'+name+'('))
            self.assertLess(body.index('orig'+name+'('),body.index('suspendLostDevice(chain,hr)'))
            self.assertLess(body.index('suspendLostDevice(chain,hr)'),body.index('recordPrivateResizeReturn(suspended,ownerBefore,hr)'))
        install=hooks.split('bool installPrivateResizeGuard(',1)[1].split('HRESULT STDMETHODCALLTYPE hookPresent(',1)[0]
        self.assertIn('query!=S_OK&&query!=E_NOINTERFACE',install)
        self.assertIn('hookPrivateResizeBuffers1',install)
        self.assertLess(install.index('privateResizeGuard.arm(chain)'),install.index('MH_EnableHook(targets[i])'))
        present = hooks.split('HRESULT STDMETHODCALLTYPE hookPresent(', 1)[1].split('bool installPresent(', 1)[0]
        self.assertLess(present.index('const auto hr=origPresent('), present.index('suspendLostDevice(chain,hr,alternate)'))
        self.assertLess(present.index('suspendLostDevice(chain,hr,alternate)'), present.index('livePublication.present('))
        self.assertLess(present.index('suspendLostDevice(chain,hr,alternate)'),present.index('privateResizeWitness.present('))
        self.assertIn('chain==captureChain()&&ordinary,hr==S_OK)',present)
        self.assertLess(present.index('const bool resizeWitnessBefore='),present.index('const auto hr=origPresent('))
        self.assertIn('if(resizeWitnessBefore&&captureThread()&&privateResizeWitness.present(',present)
        self.assertEqual(hooks.count('notePrivateResizeTemporalAttempt();'),8)
        self.assertIn('if(safeReplacement)notePrivateResizeTemporalAttempt();',hooks)
        self.assertIn('native_resize_temporal_attempt_after_suspend',hooks)

    def test_temporal_call_witness_checks_before_and_after_native_operations(self):
        root=Path(__file__).resolve().parents[1]
        hooks=(root/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        witness=hooks.split('struct PrivateTemporalCall {',1)[1].split('void STDMETHODCALLTYPE hookDispatch(',1)[0]
        self.assertIn('nativeQueries.clearSince(epoch)',witness)
        self.assertIn('interval==geometryInterval',witness)
        self.assertIn('liveDlaaRoute.invalidateLiveInterval();',witness)
        self.assertIn('privateSrAwaiting=privateSrBlitSubmitted=false;',witness)
        dispatch=hooks.split('void STDMETHODCALLTYPE hookDispatch(',1)[1].split('void STDMETHODCALLTYPE ',1)[0]
        self.assertLess(dispatch.index('if(!temporal.valid())temporal.reject();'),dispatch.index('liveDlaaRoute.depth('))
        self.assertIn('if(!temporal.valid())temporal.reject();',dispatch.split('liveDlaaRoute.depth(',1)[1])
        draw=hooks.split('bool nativeDlaaDraw(',1)[1].split('bool sceneGeometryDepthExtent(',1)[0]
        self.assertIn('const bool safeReplacement=querySafe&&joined&&covered&&temporal.valid();',draw)
        self.assertIn('return hr==S_OK; // an issued replacement is not repeated',draw)
        guard='if(!temporal.valid()){pendingRefusal("temporal");temporal.reject();return false;}'
        self.assertLess(draw.index(guard),draw.index('const bool submitted=liveDlaaRoute.liveDraw('))
        after=draw.split('const bool submitted=liveDlaaRoute.liveDraw(',1)[1]
        self.assertLess(after.index('if(!temporal.valid())'),after.index('if(privateSr'))
        self.assertIn('if(submitted&&publicationActivationSink)privateTrialComposed=true;',after)
        self.assertIn('return submitted;',after)

    def test_private_raster_witness_guards_synchronous_trampoline(self):
        root=Path(__file__).resolve().parents[1]
        hooks=(root/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        wrapper=(root/'native-runtime/native_draw_submission.hpp').read_text(encoding='utf-8')
        witness=hooks.split('struct PrivateRasterWitness {',1)[1].split('template<class Draw>',1)[0]
        self.assertIn('nativeQueries.clearSince(epoch)',witness)
        self.assertIn('interval==geometryInterval',witness)
        self.assertIn('!privateResizeGuard.suspended()',witness)
        self.assertLess(wrapper.index('if(!self.checkBoundary())return;'),wrapper.index('self.issued=true;self.original();'))
        self.assertLess(wrapper.index('const auto hr=cb.apply('),wrapper.index('checkBoundary();',wrapper.index('const auto hr=cb.apply(')))
        for start,end in (('bool nativeViewportDraw(','bool nativeGeometryDraw('),('bool nativeGeometryDraw(','void STDMETHODCALLTYPE hookDraw(')):
            body=hooks.split(start,1)[1].split(end,1)[0]
            self.assertLess(body.index('PrivateRasterWitness rasterWitness('),body.index('geometryCallbacks.apply('))
            self.assertIn('else if(!rasterWitness.valid())',body)
            self.assertLess(body.index('submit.admit=PrivateRasterWitness::admit'),body.index('submit.apply('))
            self.assertIn('else if(submit.boundaryRefused)rasterWitness.reject();',body)
            self.assertIn('return issued;',body)

    def test_nonlogical_present_preservation_requires_final_query_witness(self):
        root=Path(__file__).resolve().parents[1]
        hooks=(root/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        present=hooks.split('HRESULT STDMETHODCALLTYPE hookPresent(',1)[1].split('bool installPresent(',1)[0]
        self.assertLess(present.index('const auto* selectedBeforePresent=captureChain();'),present.index('const auto hr=origPresent('))
        self.assertIn('selectedBeforePresent&&selectedBeforePresent==captureChain()&&',present)
        for role in ('Alternate','Test'):
            line=present.split('const bool preserve'+role+'=fc4native::privateNonlogicalPresentPreserves(',1)[1].split(';',1)[0]
            self.assertIn('queryClearBeforePresent,finalPresentWitness)',line)
        self.assertIn('const bool ignoreBoundary=preserveIndependent||preserveAlternate||preserveTest;',present)
        test=present.split('const bool selectedTest=',1)[1].split(';',1)[0]
        self.assertIn('(combinedCallbacks.viewportTrial||privatePermissiveDiagnostic)',test)
        self.assertIn('geometryReady&&!geometryFault&&livePublication.ready()',test)
        self.assertIn('!contextConflict.load()&&!privateResizeGuard.suspended()',test)
        self.assertIn('exactDiagnosticPublication=mask==0;',present)
        self.assertIn('prototypeNativeRouteReady=fc4native::prototypeNativeArmReady(mask,queryClearAtReturn,stableSelected);',present)
        self.assertIn('const bool queryClearAtReturn=captureThread()&&(!nativeUploadEnabled||nativeQueries.clear());',present)
        self.assertIn('const bool presentMutationObserved=!presentMutation.valid();',present)
        self.assertIn('!finalPresentWitness&&!geometryWarmup.armed()&&!privateTrialComposed)\n        expireUploads();',present)
        uploads=present.split('auto expireUploads=',1)[1].split('auto expireInputs=',1)[0]
        self.assertIn('nativeUploadMirror.boundary();motionUpload112.boundary();motionUpload128.boundary();',uploads)
        self.assertNotIn('liveDlaaRoute.boundary()',uploads)
        self.assertEqual(present.count('liveDlaaRoute.boundary()'),1)
        self.assertEqual(present.count('expireInputs();'),2)
        self.assertLess(present.index('expireUploads(); // refresh mirrors only'),present.index('++geometryInterval;'))
        dispatch=hooks.split('void STDMETHODCALLTYPE hookDispatch(',1)[1].split('void STDMETHODCALLTYPE hookDispatchIndirect(',1)[0]
        self.assertIn('liveDlaaRoute.liveInterval()!=geometryInterval',dispatch)
        self.assertLess(dispatch.index('diagnostic_live_interval_mismatch'),dispatch.index('liveDlaaRoute.depth(c,key,commandOrdinal,x,y,z)'))
        self.assertIn('diagnostic_prototype_endpoint_arm mask=%u mutation=%u query_epoch=%u',present)
        self.assertIn('const bool retainDiagnosticHistory=joined&&exactDiagnosticPublication;',present)
        self.assertIn('if(fc4native::privatePrototypeLiveBuilt())',present)
        self.assertIn('geometryWarmup.presentPrototype(prototypeNativeRouteReady,exactDiagnosticPublication,privateTrialComposed,recoverable,recoverablePostCompose);',present)
        self.assertIn('!nativeQueries.lossMask()&&prototypeNativeRouteReady&&',present)
        self.assertIn('firstRefusalBeforePresent==First::sealedDepthWrite',present)
        self.assertLess(present.index('const auto firstRefusalBeforePresent='),present.index('geometryFrame.reset(privateCoverageOnly,privatePermissiveDiagnostic)'))
        self.assertIn('geometryWarmup.prototypeAborts())?1:0',present)
        self.assertIn('TS::prototype_retry,geometryWarmup.prototypeRetries()',present)
        self.assertIn('const bool retainDiagnosticHistory=joined&&exactDiagnosticPublication;',present)
        self.assertIn('diagnosticSealBeforePresent&&mask',present)
        self.assertIn('if((independent&&!preserveIndependent)||(alternate&&!preserveAlternate)||(selectedTest&&!preserveTest))expireInputs();',present)
        independent=present.split('const bool preserveIndependent=fc4native::nativeIndependentPresentPreserves(',1)[1].split(';',1)[0]
        self.assertIn('independent,observedPrivateOwner,',independent)
        self.assertIn('stableSelected,queryClearBeforePresent,finalPresentWitness)',independent)
        self.assertLess(present.index('const auto hr=origPresent('),present.index('const bool preserveIndependent='))
        self.assertIn('if(preserveAlternate)trialHit(TS::alternate_ignored);',present)
        self.assertLess(present.index('const auto hr=origPresent('),present.index('const bool preserveAlternate='))
        self.assertLess(present.index('if((independent&&!preserveIndependent)||(alternate&&!preserveAlternate)||(selectedTest&&!preserveTest))expireInputs();'),present.index('livePublication.present('))
        self.assertNotIn('alternate&&hr==S_OK',present)

    def test_original_present_blocks_private_render_interventions(self):
        hooks=(Path(__file__).resolve().parents[1]/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        dispatch=hooks.split('void STDMETHODCALLTYPE hookDispatch(',1)[1].split('void ',1)[0]
        self.assertIn('const bool wantsDepth=!presentMutationWitness&&selected&&',dispatch)
        self.assertIn('const bool learnDepth=!presentMutationWitness&&selected&&',dispatch)
        self.assertLess(dispatch.index('notePresentMutation(c,PresentTail::other,PresentTail::opDispatch);'),dispatch.index('const bool wantsDepth='))
        draw=hooks.split('bool nativeDlaaDraw(',1)[1].split('bool sceneGeometryDepthExtent(',1)[0]
        self.assertLess(draw.index('if(presentMutationWitness||'),draw.index('PrivateTemporalCall temporal('))
        geometry=hooks.split('bool nativeGeometryDraw(',1)[1].split('void STDMETHODCALLTYPE hookDraw(',1)[0]
        guard='if(presentMutationWitness){census.set(RasterDisposition::pipelineBlocked);return false;}'
        self.assertLess(geometry.index(guard),geometry.index('geometryCallbacks.apply('))
        self.assertLess(geometry.index(guard),geometry.index('submit.apply('))
        self.assertLess(geometry.index('if(privateCoverageOnly){census.set(RasterDisposition::outsideProjection);return false;}'),geometry.index('submit.apply('))
        spatial=hooks.split('bool spatialDraw(',1)[1].split('bool uploadOwner(',1)[0]
        self.assertLess(spatial.index('if(presentMutationWitness||'),spatial.index('spatialPreview.replace('))
        self.assertIn('witness.observe(!presentMutationWitness&&active.load()',hooks)
        self.assertIn('return !enabled||(!presentMutationWitness&&active.load()',hooks)
        # The Draw hook still forwards the original when the adapters refuse.
        direct=hooks.split('void STDMETHODCALLTYPE hookDraw(',1)[1].split('void STDMETHODCALLTYPE hookDrawIndexed(',1)[0]
        self.assertIn('return;}origDraw(c,n,start);',direct)

    def test_present_mutation_witness_is_scoped_and_consumed(self):
        root=Path(__file__).resolve().parents[1]
        hooks=(root/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        present=hooks.split('HRESULT STDMETHODCALLTYPE hookPresent(',1)[1].split('bool installPresent(',1)[0]
        self.assertLess(present.index('if(inside)return origPresent'),present.index('presentMutationWitness=&presentMutation;'))
        self.assertIn('const bool observedPrivateOwner=captureThread()&&nativeUploadEnabled&&publicationActivationSink&&liveDlaaActive.load();',present)
        self.assertIn('if(observedPrivateOwner)presentMutationWitness=&presentMutation;',present)
        self.assertLess(present.index('presentMutationWitness=&presentMutation;'),present.index('const auto hr=origPresent('))
        self.assertLess(present.index('const auto hr=origPresent('),present.index('presentMutationWitness=nullptr;'))
        self.assertLess(present.index('presentMutationWitness=nullptr;'),present.index('const bool finalPresentWitness=presentMutation.observe(queryClearAfterPresent);'))
        self.assertIn('if(presentMutationWitness&&!overlayInternal&&c==context.Get())',hooks)
        self.assertIn('presentMutationWitness->observe(false);',hooks)
        bind=hooks.split('void STDMETHODCALLTYPE hookPSSetShader(',1)[1].split('template<class View>',1)[0]
        bind=self.active_hook_body(bind,"origBind(c,s,instances,count)")
        self.assertLess(bind.index('notePresentMutation(c,PresentTail::shaderBinding,PresentTail::opShader);'),bind.index('origBind('))
        self.assertEqual(bind.count('origBind('),1)
        for signature,operation in (('void STDMETHODCALLTYPE hookDispatch(', 'opDispatch'), ('void STDMETHODCALLTYPE hookDispatchIndirect(', 'opIndirect'), ('template<class Draw> bool opaqueGeometryDraw(', 'opIndirect')):
            self.assertIn('notePresentMutation(c,PresentTail::other,PresentTail::'+operation+');',hooks.split(signature,1)[1].split('}',1)[0])
        observed=hooks.split('void observe(',1)[1].split('incrementCounter(drawsSelected)',1)[0]
        self.assertIn('fc4native::prototypePresentDrawRefusals(c)',observed)
        self.assertIn('if(!refused)tailKind=PresentTail::nonImage;',observed)
        self.assertIn('fc4native::prototypePresentDxgiTail(c,presentComposedSource,refused,geometryOutputWidth,geometryOutputHeight,count,start,',observed)
        self.assertIn('tailKind=PresentTail::nativeDxgi;',observed)
        self.assertIn('tailKind=PresentTail::nativeDxgiUnjoined;',observed)
        self.assertNotIn('tailKind=PresentTail::nativeOffscreen;',observed)
        self.assertIn('prototypeDxgiDrawShape(kind,count,start,instances,firstInstance)',observed)
        self.assertIn('const auto bridge=callerMask==0?',observed)
        for guard in ('!nativeQueries.clear()?8u:0u','nativeQueries.lossMask()?16u:0u','contextConflict.load()?32u:0u','privateResizeGuard.suspended()?64u:0u','instances=%u first_instance=%u caller_mask=%u'):
            self.assertIn(guard,observed)
        frame=(Path(__file__).resolve().parents[1]/'native-runtime/native_geometry_frame.hpp').read_text(encoding='utf-8')
        offscreen=frame.split('inline bool prototypePresentOffscreenTail(',1)[1].split('inline bool nonCameraColorPass(',1)[0]
        for required in ('refusals!=1u','9b308968c6040bf3','11fbd79683230e08','if(depth||!targets[0])','if(targets[i])return fail(3)','DXGI_FORMAT_R16G16B16A16_FLOAT','DXGI_USAGE_BACK_BUFFER','vd.Texture2D.MipSlice','prototypePresentOffscreenAllocation(d,width,height)'):
            self.assertIn(required,offscreen)
        allocation=frame.split('inline bool prototypePresentOffscreenAllocation(',1)[1].split('struct PrototypePresentOffscreenDetails',1)[0]
        for required in ('d.Width==width&&d.Height==height','d.MipLevels>=1','d.ArraySize==1','!d.CPUAccessFlags','!(d.MiscFlags&~UINT(D3D11_RESOURCE_MISC_GENERATE_MIPS))','D3D11_BIND_SHADER_RESOURCE'):
            self.assertIn(required,allocation)
        self.assertIn('diagnostic_present_offscreen_refused reason=',observed)
        self.assertIn('tailDetails.usageResult',observed)
        self.assertIn('diagnostic_present_dxgi_refused reason=',observed)
        for marker in ('diagnostic_dxgi_viewports','diagnostic_dxgi_state','diagnostic_dxgi_inputs'):
            self.assertIn(marker,observed)
        self.assertIn('prototypeDxgiViewport(views[0],n,width,height)',frame)
        vp=frame.split('inline bool prototypeDxgiViewport(',1)[1].split('inline PrototypeDxgiTail prototypePresentDxgiBindings(',1)[0]
        for guard in ('!n||n>capacity','std::isfinite(v)','vp.MinDepth>vp.MaxDepth','x+w>=width&&y+h>=height','std::floor(x)==x'):
            self.assertIn(guard,vp)
        shape=frame.split('inline constexpr bool prototypeDxgiDrawShape(',1)[1].split('inline constexpr bool prototypeDxgiDestinationUsage(',1)[0]
        for guard in ('kind==FC4DrawDirect||kind==FC4DrawInstanced','count==4','start==0','instances==1','firstInstance==0'):
            self.assertIn(guard,shape)
        bridge=frame.split('inline PrototypeDxgiTail prototypePresentDxgiBindings(',1)[1].split('inline bool nonCameraColorPass(',1)[0]
        for required in ('prototypeDxgiDestinationUsage(usage)','prototypePresentDrawRefusals(c)!=1u','targetId.Get()!=dstId.Get()','composedId.Get()==dstId.Get()','D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP','D3D11_SRV_DIMENSION_TEXTURE3D','prototypePresentBridgeBinding(c,composed,destination,0,width,height)','actualId.Get()==composedId.Get()','dxgi->GetUsage(&usage)!=S_OK'):
            self.assertIn(required,bridge)
        self.assertIn('ScopedPresentBackbuffer composedSource(completedPrototypeTail?chain:nullptr)',present)
        self.assertLess(present.index('presentComposedHold=&composedSource'),present.index('const auto hr=origPresent('))
        self.assertGreater(present.index('presentComposedHold=nullptr;composedSource.reset();'),present.index('const auto hr=origPresent('))
        self.assertIn('presentComposedHold?presentComposedHold->get():nullptr',observed)
        gate=(Path(__file__).resolve().parents[1]/'native-runtime/native_publication_gate.hpp').read_text(encoding='utf-8')
        hold=gate.split('class ScopedPresentBackbuffer {',1)[1].split('// Selected render-owner only.',1)[0]
        self.assertIn('chain->GetBuffer(0,IID_PPV_ARGS(source_.GetAddressOf()))!=S_OK',hold)
        self.assertIn('GetCurrentThreadId()!=owner_||insideDraw||internal||!source_',hold)
        self.assertIn('ScopedPresentBackbuffer(const ScopedPresentBackbuffer&)=delete',hold)
        endpoint=present.split('const bool safeUnjoinedPrototypeTail=',1)[1].split(';',1)[0]
        for required in ('completedPrototypeTail','tailMutation.recoverableUnjoined()','geometryFrame.diagnosticReady()','liveDlaaRoute.completedNativePublication()','livePublication.matchedCurrent()'):
            self.assertIn(required,endpoint)
        recovery=present.split('const bool recoverablePostCompose=',1)[1].split(';',1)[0]
        for required in ('firstRefusalBeforePresent==First::none','diagnosticMask==64u','safeUnjoinedPrototypeTail','queryClearAfterPresent','!nativeQueries.lossMask()','prototypeNativeRouteReady'):
            self.assertIn(required,recovery)
        self.assertIn('notePresentMutation(c,tailKind,PresentTail::opDraw);',observed)
        self.assertIn('if(mutation){',hooks)
        self.assertIn('if(presentTailWitness&&upload&&!overlayInternal&&c==context.Get()){',hooks)
        self.assertIn('fc4native::prototypePresentReadback(upload)',hooks)
        self.assertIn('checkNativeWriteOwner(c,true,r,PresentTail::opMap,type==D3D11_MAP_READ);',hooks)
        self.assertIn('checkNativeWriteOwner(c,true,dst,PresentTail::opCopyResource,true);',hooks)
        self.assertIn('checkNativeWriteOwner(c,true,nullptr,PresentTail::opExecute);',hooks)
        self.assertIn('tailMutation.unsafeOperations()',present)
        for name in ('Begin','End'):
            self.assertIn('checkNativeWriteOwner(c,false);',hooks.split('void STDMETHODCALLTYPE hook'+name+'(',1)[1].split('}',1)[0])
        # The five strict/other consumers retain the original witness.
        self.assertEqual(present.count('queryClearBeforePresent,finalPresentWitness'),5)
        diagnostic=present.split('const auto mask=fc4native::diagnosticPublicationRefusals(',1)[1].split(';',1)[0]
        self.assertIn('selectedDepthBeforePresent,queryClearBeforePresent,finalDiagnosticPresentWitness',diagnostic)
        tail=present.split('const bool completedPrototypeTail=',1)[1].split(';',1)[0]
        for required in ('eligible','ordinary','privatePermissiveDiagnostic','privatePrototypeLiveBuilt()','privateTrialComposed','diagnosticBeforePresent','selectedDepthBeforePresent','queryClearBeforePresent','!nativeQueries.lossMask()','liveDlaaRoute.completedNativePublication()','livePublication.matchedCurrent()'):
            self.assertIn(required,tail)
        safe=present.split('const bool safePrototypeTail=',1)[1].split(';',1)[0]
        for required in ('completedPrototypeTail','stableSelected','hr==S_OK','queryClearAfterPresent','queryClearAtReturn','!nativeQueries.lossMask()','tailMutation.safe()','geometryFrame.diagnosticReady()','mainDepthSelection.currentMatchesSelection()','liveDlaaRoute.completedNativePublication()','livePublication.matchedCurrent()'):
            self.assertIn(required,safe)
        self.assertIn('if(safePrototypeTail)expireUploads();',present)
        clear=hooks.split('void STDMETHODCALLTYPE hookClearDsv(',1)[1].split('void STDMETHODCALLTYPE hookClearUavUint(',1)[0]
        for required in ('privatePermissiveDiagnostic','privatePrototypeLiveBuilt()','privateTrialComposed','!insideDraw','!presentMutationWitness','nativeQueries.clear()','!nativeQueries.lossMask()','mainDepthSelection.currentMatchesSelection()','liveDlaaRoute.completedNativePublication()','livePublication.matchedCurrent()','geometryFrame.notePrototypeRetiredDepth(v,flags,completedBlit)','geometryFrame.opaqueDepthWrite(r.Get());'):
            self.assertIn(required,clear)
        clear=self.active_hook_body(clear,"origClearDsv(c,v,flags,depth,stencil)")
        self.assertEqual(clear.count('origClearDsv(c,v,flags,depth,stencil);'),1)
        projection=hooks.split('bool nativeGeometryDraw(',1)[1].split('void STDMETHODCALLTYPE hookDraw(',1)[0]
        retired=projection.split('// Owner Pass114:',1)[1].split('// Native writer already classified',1)[0]
        for required in ('privatePermissiveDiagnostic','privatePrototypeLiveBuilt()','privateTrialComposed','nativeQueries.clear()','!nativeQueries.lossMask()','mainDepthSelection.currentMatchesSelection()','liveDlaaRoute.completedNativePublication()','livePublication.matchedCurrent()','geometryFrame.prototypeRetiredStencilPass','7b308974ced279d56','5983c82ad630d1de','return false;'):
            self.assertIn(required,retired)
        self.assertNotIn('submit.apply',retired)
        self.assertNotIn('geometryFrame.uncovered',retired)
        self.assertIn('queryClearBeforePresent&&finalPresentWitness);',present)

    def test_projection_material_reflection_metadata_single_lookup(self):
        hooks=(Path(__file__).resolve().parents[1]/"native-runtime/native_hooks.cpp").read_text(encoding="utf-8")
        lookup=hooks.split("std::array<char,65> pixelDigest(",1)[1].split("unsigned pixelColorSlots(",1)[0]
        self.assertIn("if(colorSlots)*colorSlots=fc4native::unknownPixelColorSlots;",lookup)
        self.assertLess(lookup.index("if(colorSlots)*colorSlots=fc4native::unknownPixelColorSlots;"),lookup.index("if(!shader)return {};"))
        self.assertLess(lookup.index("std::lock_guard<std::mutex> lock(mutex);"),lookup.index("if(colorSlots)*colorSlots=e->colorSlots;"))
        self.assertEqual(lookup.count("pixelIdentities.find("),1)
        draw=hooks.split("bool nativeGeometryDraw(",1)[1].split("info.projectionMaterialNativeChromaBytes=",1)[0]
        self.assertEqual(draw.count("nullptr,nullptr,nullptr,nullptr,&slots)"),3)
        self.assertEqual(draw.count("pixel.Get(),slots,nullptr,!geometryFrame.ready())"),3)
        self.assertIn("&nativeChromaBytes,&materialColorSlots)",draw)
        self.assertIn("ps.Get(),materialColorSlots,&materialRaster,!late)",draw)
        self.assertIn("info.projectionMaterialSlots=material?materialColorSlots:0u;",draw)
        self.assertNotIn("pixelColorSlots(ps.Get())",draw)
        self.assertNotIn("pixelColorSlots(pixel.Get())",draw)

    def test_coverage_pair_activity_cannot_count_as_seal(self):
        hooks=(Path(__file__).resolve().parents[1]/'native-runtime/native_hooks.cpp').read_text(encoding='utf-8')
        present=hooks.split('HRESULT STDMETHODCALLTYPE hookPresent(',1)[1].split('bool installPresent(',1)[0]
        self.assertLess(present.index('mainDepthSelection.currentPairObserved()'),present.index('const auto hr=origPresent('))
        self.assertIn('hr==S_OK&&(mainDraw!=previousMainDraw||coveragePairBeforePresent)',present)
        self.assertIn('if(mainDraw!=previousMainDraw&&fc4native::nativeGeometryPublicationVerified',present)
        self.assertIn('privateCoverageStall.observe(counters[drawsSelected].load',present)

    def test_material_depth_phase_authority_is_one_call(self):
        root=Path(__file__).resolve().parents[1]
        host=(root/'private-ngx/ngx_proxy_host.cpp').read_text(encoding='utf-8')
        binding=(root/'src/dunia_jitter_draw.cpp').read_text(encoding='utf-8').split('HRESULT WINAPI DuniaNativeJitterBinding::apply(',1)[1]
        self.assertIn('const bool beforeSeal=!h.projectionPhase.sealed&&!h.trialSealedInterval;',host)
        self.assertLess(host.index('projectionMaterialPair(*info,beforeSeal)'),host.index('h.binding.materialBeforeSeal=beforeSeal;'))
        self.assertLess(binding.index('binding->materialBeforeSeal=false;'),binding.index('binding->policy('))
        consume=binding.index('const bool materialBeforeSeal=binding->materialBeforeSeal;')
        self.assertLess(binding.index('binding->policy('),consume)
        self.assertLess(consume,binding.index('binding->materialBeforeSeal=false;',consume))
        self.assertLess(binding.index('projectionMaterialPair(*info,materialBeforeSeal)'),binding.index('binding->draw->drawFromUpload('))

    def test_scratch_state_device_affinity(self):
        root = Path(__file__).resolve().parents[1]
        for name, method in [('fps_overlay', 'FpsOverlay::draw'), ('spatial_preview', 'SpatialPreview::replace')]:
            source = (root/f'native-runtime/{name}.cpp').read_text(encoding='utf-8')
            use = source.split(method, 1)[1]
            self.assertLess(use.index('if(device_&&device_.Get()!=d)return E_INVALIDARG;'), use.index('Restore restore('))
            self.assertIn('device_=d;failed_=false;return S_OK;', source)

    def test_private_validation_gates(self):
        root = Path(__file__).resolve().parents[1]
        public = (root/'CMakeLists.txt').read_text(encoding='utf-8')
        private = (root/'private-ngx/CMakeLists.txt').read_text(encoding='utf-8')
        build = (root/'private-ngx/build_private_proxy.ps1').read_text(encoding='utf-8')
        self.assertIn('OBJECT private-ngx/ngx_proxy_host.cpp',public)
        self.assertIn('FC4_PRIVATE_PERMISSIVE_DIAGNOSTIC NOMINMAX WIN32_LEAN_AND_MEAN',public)
        self.assertIn('out of every runtime target',public)
        self.assertIn('/analyze /we6011 /we6001',public)
        self.assertIn('/analyze /we6011 /we6001',private)
        self.assertIn('TARGET_DIRECTORY FC4D3D11Proxy PROPERTIES COMPILE_OPTIONS',private)
        self.assertIn('Get-Command cmake -ErrorAction SilentlyContinue',build)
        self.assertIn('Microsoft Visual Studio\\Installer\\vswhere.exe',build)
        self.assertIn('function Invoke-Checked',build)
        self.assertLess(build.index('function Invoke-Checked'),build.index('Invoke-Checked $cmakeExe @(\'--version\')'))
        self.assertIn('Invoke-Checked $cmakeExe @(\'--version\')',build)
        self.assertLess(build.index("'test_private_ngx_trial.py'"),build.index('$receipt = [ordered]'))
        self.assertIn("$sidecarTest = Join-Path $repo 'audit\\test_direct_dlaa_sidecar.ps1'",build)
        self.assertIn('& $sidecarTest',build)
        self.assertLess(build.index('& $sidecarTest'),build.index('$receipt = [ordered]'))
        self.assertIn("checks=@('test_private_ngx_trial.py','test_direct_dlaa_sidecar.ps1','direct_dlaa_core_test','warp_direct_dlaa_test')",build)
        fixture=build.split("if ($EnablePermissiveDiagnostic) {",2)[-1]
        self.assertIn("'--target','FC4PrivatePrototypeChecks'",fixture)
        self.assertLess(build.index("'--target','FC4PrivatePrototypeChecks'"),build.index("$receipt = [ordered]"))
        checks=(root/'private-ngx/prototype_checks.cmake').read_text(encoding='utf-8')
        self.assertIn('include("${CMAKE_CURRENT_SOURCE_DIR}/prototype_checks.cmake")',private)
        self.assertIn("add_custom_target(FC4PrivatePrototypeChecks",checks)
        self.assertIn("DEPENDS",checks)
        for target in ("native_geometry_warmup_test","warp_hooks_test","warp_frame_surface_probe_test","dunia_constants_test","d3d11_motion_decode_test","warp_constant_capture_test","d3d11_frame_test","d3d11_snapshot_test"):
            self.assertIn('COMMAND "$<TARGET_FILE:'+target+'>"',checks)
            self.assertIn(target,checks.split("DEPENDS",1)[1])
            self.assertNotIn("'--target','"+target+"'",fixture)
        self.assertEqual(checks.count('COMMAND "$<TARGET_FILE:'),9)
        self.assertIn('COMMAND "$<TARGET_FILE:warp_hooks_test>" dxgi-pixels',checks)
        self.assertIn("eight targeted native/temporal/WARP fixtures passed (nine executions)",fixture)
        import re
        commands = re.findall(r'COMMAND "\$<TARGET_FILE:([^>]+)>"(?: (dxgi-pixels))?',checks)
        self.assertEqual([target+(" "+arg if arg else "") for target,arg in commands],PROTOTYPE_CHECKS)
        declared=fixture.split('$prototypeChecks = @(',1)[1].split(')',1)[0]
        self.assertEqual(re.findall(r"'([^']+)'",declared),PROTOTYPE_CHECKS)
        self.assertLess(fixture.index("'--target','FC4PrivatePrototypeChecks'"),fixture.index('$prototypeChecks = @('))
        self.assertIn('prototype_checks=$prototypeChecks',build)
        child=(root/'audit/prototype-build-graph/child/CMakeLists.txt').read_text(encoding='utf-8')
        self.assertIn('target_compile_definitions(d3d11_snapshot_test PRIVATE FC4_FAIL_FIXTURE)',child)
        workflow=(root/'.github/workflows/native.yml').read_text(encoding='utf-8')
        self.assertIn("branches: [main, prototype-live, 'claude/**', 'chatgpt/enhanced-features']",workflow)
        self.assertIn("cancel-in-progress: true",workflow)
        self.assertIn("Parse private prototype build script",workflow)

    def test_unique_game_guard_cmake_registration(self):
        # Check the specific duplicate introduced by CI412 even on the
        # SDK-less / non-Windows audit job. CMake still checks all targets.
        root = Path(__file__).resolve().parents[1]
        source = (root/'native-runtime/CMakeLists.txt').read_text(encoding='utf-8')
        self.assertEqual(source.count('add_executable(game_build_guard_test '),1)
        self.assertEqual(source.count('add_test(NAME native_game_build_guard '),1)

    def test_roundtrip(self):
        install(self.folder,self.payload,self.check)
        self.assertTrue((self.folder/RECEIPT).exists())
        result = uninstall(self.folder)
        self.assertEqual(set(result["removed"]),set(NAMES))
        self.assertFalse(result["retained"])
        self.assertEqual(list(self.folder.iterdir()),[])

    def test_conflict_and_failed_preflight(self):
        (self.folder/"dxgi.dll").write_bytes(b"original")
        with self.assertRaises(ValueError):
            install(self.folder,self.payload,self.check)
        self.assertEqual((self.folder/"dxgi.dll").read_bytes(),b"original")
        (self.folder/"dxgi.dll").unlink()
        with self.assertRaises(ValueError):
            install(self.folder,self.payload,lambda _: {"static_checks_pass":False})
        self.assertEqual(list(self.folder.iterdir()),[])

    def test_changed_file_retained(self):
        install(self.folder,self.payload,self.check)
        (self.folder/NAMES[0]).write_bytes(b"changed")
        result = uninstall(self.folder)
        self.assertEqual(result["retained"],[NAMES[0]])
        self.assertTrue((self.folder/RECEIPT).exists())
        self.assertEqual((self.folder/NAMES[0]).read_bytes(),b"changed")

if __name__ == "__main__":
    unittest.main()
