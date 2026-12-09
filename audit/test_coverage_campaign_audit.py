import unittest
import coverage_campaign_audit as audit


def fixture(sealed=594,commit="d"*40):
    zeros=" ".join(k+"=0" for k in audit.NO_MUTATION)
    return {"schema":1,"source_commit":commit,"mode":"coverage_only","process_exit_code":0,
            "application_crash_check":{"status":"no_matching_event"},
            "logs":{"trial.ngx-trial.log":["native_projection_coverage_only pid=1 tid=2 value=0x00000000"],
                    "trial.ngx-progress.log":[f"sample=20 present=700 coverage_scene_present=600 coverage_sealed_present={sealed} "+zeros]}}


class CampaignTests(unittest.TestCase):
    def test_threshold_and_missing(self):
        a=audit.aggregate([("base_water",fixture(),"a"*64),("valley_of_the_yetis",fixture(593),"b"*64)])
        self.assertTrue(a["scenes"]["base_water"]["target_met_numeric"])
        self.assertFalse(a["scenes"]["valley_of_the_yetis"]["target_met_numeric"])
        self.assertEqual(a["scenes"]["base_menus_map"]["status"],"not_tested")
        self.assertFalse(a["activation_allowed"])
    def test_raster_census(self):
        state=",".join(["0"]*15)
        slots="".join(" slot"+str(i)+"="+",".join(["0"]*12) for i in range(9))
        row=f"vs={'a'*64} ps={'b'*64} stage=5 count=7 state={state}"+slots
        record=fixture()
        record["logs"]["trial.ngx-pairs.log"]=["present=700 total=9 overflow=2",row]
        result=audit.aggregate([("base_water",record,"c"*64)])
        self.assertEqual(result["census_shader_union"],["a"*64,"b"*64])
        self.assertEqual(result["census_overflow"],2)
        self.assertEqual(result["census_pairs"][0]["count"],7)
        self.assertEqual(result["sessions_without_census"],0)
        record["logs"]["trial.ngx-pairs.log"].append(row)
        with self.assertRaises(ValueError):audit.aggregate([("base_water",record,"c"*64)])

    def test_weighted_refusal_priority_and_separate_census_stages(self):
        vs="a"*64;ps="b"*64;other="c"*64
        state="1,"+",".join(["0"]*14)
        slots="".join(" slot"+str(i)+"="+",".join(["0"]*12) for i in range(9))
        def census(stage,n,selected=True):
            return f"vs={vs} ps={ps} stage={stage} count={n} state={state if selected else '0'+state[1:]}"+slots
        def refusal(pixel,stage,n):
            return f"vs={vs} ps={pixel} class=2 depthOnly=0 material=0 materialReason=2 materialRefusal=screenProof hr=0x00000001 stage={stage} count={n}"
        record=fixture()
        record["logs"]["trial.ngx-pairs.log"]=["present=690 total=34 overflow=3",
            census(5,10),census(6,8),census(7,2),census(5,11,False)]
        record["logs"]["trial.ngx-refusals.log"]=["present=690 total=20 overflow=4",
            refusal(ps,0,8),refusal(ps,4,4),refusal(other,3,4)]
        corpus={"scope":"private_installed_archive_shader_metadata","source_commit":"d"*40,
                "shaders":[{"sha256":vs,"classification":{"class":"camera_projection_candidate"}},
                           {"sha256":ps,"classification":{"class":"unknown"}}]}
        result=audit.aggregate([("base_water",record,"d"*64),("base_combat",fixture(),"e"*64)],corpus)
        data=result["refusal_priority_by_scene"]["base_water"]
        self.assertEqual(data["refusal_events_retained"],16)
        self.assertEqual(data["refusal_events_unretained"],4)
        self.assertEqual(data["selected_ordinary_draw_observations"],10)
        self.assertEqual(data["selected_successful_preflight_observations"],8)
        self.assertEqual(data["selected_opaque_draw_observations"],2)
        first,second=data["ranking"]
        self.assertEqual((first["ps"],first["refusal_events"],first["known_refusal_share_pct"]),(ps,12,60))
        self.assertEqual(first["refusal_stages"],{"0":8,"4":4})
        self.assertEqual(first["ps_class"],"unknown")
        self.assertEqual(second["ps_class"],"absent_from_corpus")
        self.assertEqual(second["cumulative_known_refusal_share_pct"],80)
        self.assertEqual(data["quality"]["census_snapshots_behind_progress"],1)
        self.assertEqual(data["quality"]["refusal_snapshots_behind_progress"],1)
        self.assertFalse(data["acceptance_rate_verified"])
        self.assertFalse(data["frame_impact_verified"])
        self.assertEqual(result["refusal_priority_by_scene"]["base_combat"]["quality"]["sessions_without_census"],1)
        self.assertFalse(result["activation_allowed"])

    def test_terminal_census_keeps_dispositions_separate_from_legacy(self):
        state="1,"+",".join(["0"]*14)
        slots="".join(" slot"+str(i)+"="+",".join(["0"]*12) for i in range(9))
        def row(stage,n,selected=True):
            return f"vs={'a'*64} ps={'b'*64} stage={stage} count={n} state={state if selected else '0'+state[1:]}"+slots
        record=fixture()
        record["logs"]["trial.ngx-pairs.log"]=["present=700 total=15 overflow=0 disposition=1",
            row(6,5),row(9,4),row(12,3),row(11,3,False)]
        legacy=fixture()
        legacy["logs"]["trial.ngx-pairs.log"]=["present=700 total=7 overflow=0",row(5,4),row(6,3)]
        result=audit.aggregate([("base_water",record,"c"*64),("base_water",legacy,"e"*64)])
        data=result["refusal_priority_by_scene"]["base_water"]
        self.assertEqual(data["selected_terminal_dispositions"],{"6":5,"9":4,"12":3})
        self.assertEqual(data["selected_ordinary_draw_observations"],4)
        self.assertEqual(data["selected_successful_preflight_observations"],8)
        self.assertEqual(data["quality"]["terminal_census_sessions"],1)
        self.assertEqual(data["quality"]["legacy_census_sessions"],1)
        self.assertEqual({r["census_version"] for r in result["census_pairs"]},{"legacy","terminal"})
        self.assertFalse(data["acceptance_rate_verified"])
        self.assertFalse(result["activation_allowed"])
        record["logs"]["trial.ngx-pairs.log"][0]="present=700 total=15 overflow=0"
        with self.assertRaises(ValueError):audit.aggregate([("base_water",record,"c"*64)])

    def test_counter_reset_or_malformed_ring_cannot_qualify(self):
        for bad in ("truncated",fixture()["logs"]["trial.ngx-progress.log"][0],
                    fixture()["logs"]["trial.ngx-progress.log"][0].replace("sample=20","sample=19").replace("present=700","present=640").replace("jitter_ok=0","jitter_ok=1")):
            record=fixture()
            record["logs"]["trial.ngx-progress.log"].append(bad)
            with self.assertRaises(ValueError):
                audit.aggregate([("base_water",record,"c"*64)])

    def test_mixed_and_duplicate(self):
        for other,digest in ((fixture(commit="e"*40),"b"*64),(fixture(),"a"*64)):
            with self.assertRaises(ValueError):
                audit.aggregate([("base_water",fixture(),"a"*64),("base_combat",other,digest)])
    def test_current_refusals_are_ranked(self):
        record=fixture()
        vs,ps="a"*64,"b"*64
        record["logs"]["trial.ngx-refusals.log"]=["present=700 total=9 overflow=0",
            f"vs={vs} ps={ps} class=0 vertexReason=3 vertexReasonName=layout depthOnly=0 material=0 materialReason=0 materialRefusal=none hr=0x80070057 stage=5 reason=frame_identity count=9"]
        result=audit.aggregate([("base_water",record,"c"*64)])
        self.assertEqual(result["refusal_priority_by_scene"]["base_water"]["ranking"][0]["refusal_events"],9)
        record["logs"]["trial.ngx-refusals.log"]=["present=700 total=0 overflow=0"]
        self.assertEqual(audit.aggregate([("base_water",record,"c"*64)])["refusal_pairs"],[])

    def test_refusal_union(self):
        record=fixture()
        record["logs"]["trial.ngx-refusals.log"]=["present=700 total=5 overflow=0",
            f"vs={'a'*64} ps={'b'*64} class=2 depthOnly=0 material=0 materialReason=2 materialRefusal=screenProof hr=0x00000001 stage=0 count=5"]
        corpus={"scope":"private_installed_archive_shader_metadata","source_commit":"d"*40,"shaders":[{"sha256":"a"*64}]}
        result=audit.aggregate([("base_water",record,"c"*64)],corpus)
        self.assertEqual(result["refused_shaders_absent_from_corpus"],["b"*64])
        self.assertEqual(result["refusal_pairs"][0]["count"],5)
        self.assertFalse(result["all_pairs_observed"])


if __name__=="__main__":
    unittest.main()
