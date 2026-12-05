import copy,json,math,pathlib,tempfile,unittest
from dlss_contract_verify import check_frame,expected_motion_scale,mip_reference,review,RULES,object_motion_uv,ci306_numeric_finding
class ContractTests(unittest.TestCase):
    def test_historical_scope(self):
        r=review()
        self.assertEqual(r['source_errors'],{})
        self.assertEqual(set(r['rules']),set(RULES))
        self.assertTrue(all(v['status']=='unknown' for v in r['rules'].values()))
        projection=r['scoped_findings']['projection_candidate_reversed_z']
        self.assertEqual(projection['status'],'proven')
        self.assertAlmostEqual(projection['near_depth'],1.,places=6)
        self.assertAlmostEqual(projection['far_depth'],0.,places=6)
        self.assertEqual(r['scoped_findings']['device_window_unique_selector']['status'],'violated')
        self.assertEqual(r['scoped_findings']['root_subresolution_no_bands']['status'],'violated')
        self.assertEqual(r['leads']['recorded_motion_points'],9)
        self.assertAlmostEqual(r['leads']['recorded_motion_residual_max_px'],.009059415642356239)
        self.assertEqual(r['leads']['ci220_resolve_to_compose_ordinals'],[71,71,71])
        self.assertEqual(r['txaa']['mode0_draw_episodes_v044'],237)
        self.assertEqual(r['txaa']['static_linkage']['status'],'proven')
        self.assertEqual(r['txaa']['static_linkage']['symbol'],'TxaaResolveDX')
        self.assertEqual(r['txaa']['iat_slot_rva'],0x470e070)
        self.assertEqual(r['txaa']['direct_iat_encoding_candidates'],0)
        self.assertEqual(r['txaa']['public_resolve_call']['status'],'unknown')
        self.assertEqual(r['txaa']['ci255_stack_rows'],0)
        self.assertTrue(r['txaa']['ci255_stack_ready_reported'])
        self.assertEqual(r['scoped_findings']['present_caller_unique_selector']['status'],'violated')
        self.assertEqual(r['scoped_findings']['present_caller_unique_selector']['chains'],3)
        self.assertEqual(r['scoped_findings']['present_caller_unique_selector']['distinct_return_rvas'],1)
        self.assertEqual(r['scoped_findings']['disk_unwind_mapping_complete']['status'],'violated')
        self.assertEqual(r['scoped_findings']['disk_unwind_mapping_complete']['mapped'],0)
        self.assertEqual(r['scoped_findings']['disk_unwind_mapping_complete']['observed'],4)
        self.assertEqual(r['scoped_findings']['caller_virtual_only']['status'],'proven')
        self.assertEqual(r['scoped_findings']['caller_virtual_only']['raw_size'],0)
        self.assertEqual(r['scoped_findings']['unwind_candidates_without_code']['mapped'],4)
        self.assertEqual(r['scoped_findings']['unwind_candidates_without_code']['status'],'proven')
        self.assertEqual(r['scoped_findings']['ci260_follow_coverage_complete']['status'],'violated')
        self.assertEqual(r['scoped_findings']['ci260_matching_bind_observed']['status'],'violated')
        self.assertEqual(r['scoped_findings']['ci260_matching_bind_observed']['examined_binds'],122640)
        self.assertEqual(r['scoped_findings']['ci262_marker_coverage']['status'],'proven')
        self.assertEqual(r['scoped_findings']['ci262_marker_coverage']['examined_binds'],4402)
        self.assertEqual(r['scoped_findings']['ci262_txaa_draw_stack']['status'],'proven')
        self.assertEqual(r['scoped_findings']['ci262_txaa_draw_stack']['samples'],8)
        self.assertEqual(r['scoped_findings']['ci262_txaa_draw_stack']['distinct_stacks'],1)
        self.assertEqual(r['scoped_findings']['ci262_txaa_draw_stack']['txaa_return_rva'],0x3aaf)
        self.assertEqual(r['scoped_findings']['ci262_resolve_unwind_membership']['status'],'proven')
        self.assertEqual(r['scoped_findings']['ci262_engine_virtual_only']['ranges'],10)
        self.assertEqual(r['scoped_findings']['ci262_engine_virtual_only']['status'],'proven')
        self.assertEqual(r['scoped_findings']['ci262_observed_mode_resource_free']['status'],'proven')
        ci268=r['scoped_findings']['ci268_mode0_bound_views']
        self.assertEqual(ci268['status'],'proven')
        self.assertEqual(ci268['matched_draws'],447)
        self.assertEqual(ci268['sample_modes'],[0,0])
        self.assertFalse(ci268['mode_histogram_available'])
        self.assertFalse(ci268['resource_consumption_verified'])
        self.assertFalse(r['activation_allowed'])
    def test_ci306_numeric_recomputed_scope(self):
        report=json.loads((pathlib.Path(__file__).resolve().parent/"dunia-temporal-ci306.json").read_text())
        result=review()["scoped_findings"]["ci306_camera_motion_numeric"]
        self.assertEqual(result["status"],"proven")
        self.assertEqual(result["samples"],9)
        self.assertEqual(result["object_samples"],0)
        self.assertAlmostEqual(result["max_residual_px"],.10137963753180657)
        self.assertEqual(result["quantization"]["toward_zero_matches"],18)
        self.assertEqual(result["quantization"]["nearest_matches"],8)
        self.assertFalse(result["activation_allowed"])
        report["motion"]["max_abs_error_px"]=0 # do not trust precomputed metric
        self.assertAlmostEqual(ci306_numeric_finding(report)["max_residual_px"],result["max_residual_px"])
        report["numeric_inputs"]["corrected_motion_uv"][0]=0
        self.assertEqual(ci306_numeric_finding(report)["status"],"violated")
        report["numeric_inputs"]["depth"].pop()
        self.assertEqual(ci306_numeric_finding(report)["status"],"unknown")
    def test_missing_sources(self):
        with tempfile.TemporaryDirectory() as d:
            r=review(pathlib.Path(d))
            self.assertEqual(len(r['source_errors']),20)
            self.assertTrue(all(v['status']=='unknown' for v in r['rules'].values()))
            self.assertFalse(r['activation_allowed'])
    def test_all_three_statuses_for_each_rule(self):
        matrices={k:[float(i%5==0) for i in range(16)] for k in ('cameraViewToClip','clipToCameraView','clipToPrevClip','prevClipToClip')}
        cases={
            'jitter_pixels':({'units':'render_pixels','raster':[.25,-.125],'sdk':[.25,-.125]},'sdk',[.1,0]),
            'unjittered_matrices':({'sdk':copy.deepcopy(matrices),'reference_matrices':matrices},'sdk',{}),
            'motion_scale':({'units':'pixels','extent':[2560,1440],'previous_minus_current':True,'y_down':True,'scale':[1/2560,1/1440],'vectors_jittered':False,'sdk_jittered':False},'scale',[1,1]),
            'depth_inverted':({'near':1.,'far':0.,'flag':True},'flag',False),
            'exposure':({'encoding_verified':True,'pre_exposure_verified':True,'pre_exposure':1.,'mode':'texture','sdk_auto':False,'extent':[1,1],'value':.8},'value',0),
            'mip_bias':({'policy_target':-1.5,'effective_bias':-1.5},'effective_bias',0)}
        for name,(data,key,bad) in cases.items():
            with self.subTest(rule=name):
                self.assertEqual(check_frame({name:data})[name]['status'],'unknown')
                row={**data,'independently_verified':True,'same_frame':True}
                self.assertEqual(check_frame({name:row})[name]['status'],'proven')
                self.assertEqual(check_frame({name:{**row,key:bad}})[name]['status'],'violated')
                self.assertEqual(check_frame({name:{**row,'same_frame':False}})[name]['status'],'unknown')
    def test_object_motion_uv_reference(self):
        for w,h in ((1920,1080),(3840,2160),(3440,1440)):
            recip=(1/w,1/h);center=(w/2,h/2)
            self.assertEqual(object_motion_uv((0,0,1),center,recip,(0,0)),(0.,0.))
            for a,b in zip(object_motion_uv((.2,-.4,2),center,recip,(0,0)),(.05,.1)):
                self.assertAlmostEqual(a,b)
            # Current pixel displaced by a supplied offset: subtracting it
            # recovers the stationary reference. This is not proof of live jitter.
            self.assertEqual(object_motion_uv((0,0,1),(center[0]+.25,center[1]-.125),recip,(.25,-.125)),(0.,0.))
            for a,b in zip(object_motion_uv((0,0,1),center,recip,(.25,-.125)),(.25/w,-.125/h)):
                self.assertAlmostEqual(a,b)
        for bad in ((0,0,0),(0,float("nan"),1),(0,0)):
            with self.assertRaises(ValueError):object_motion_uv(bad,(1,1),(.01,.01),(0,0))
        with self.assertRaises(ValueError):object_motion_uv((0,0,1),(1,1),(0,.01),(0,0))
    def test_motion_conventions_and_bias_reference(self):
        for extent in ((1920,1080),(2560,1440),(3840,2160),(3440,1440)):
            self.assertEqual(expected_motion_scale('pixels',extent,True,True),(1/extent[0],1/extent[1]))
            self.assertEqual(expected_motion_scale('normalized',extent,False,False),(-1,1))
            self.assertEqual(expected_motion_scale('ndc',extent,True,False),(.5,-.5))
        self.assertAlmostEqual(mip_reference(0,(2560,1440),(3840,2160),0),math.log2(2/3)-1)
        self.assertEqual(mip_reference(0,(1920,1080),(3840,2160),0),-2)
        with self.assertRaises(ValueError):mip_reference(0,(2560,1440),(3440,1440),0)
if __name__=='__main__':unittest.main()
