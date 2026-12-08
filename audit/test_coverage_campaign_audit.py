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
