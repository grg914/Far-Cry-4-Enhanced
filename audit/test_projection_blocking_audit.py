import unittest
from pathlib import Path
from unittest.mock import patch

import projection_blocking_audit as audit


class ProjectionBlockingAuditTests(unittest.TestCase):
    def test_report_targets(self):
        vs,ps,unknown="a"*64,"b"*64,"c"*64
        line=f"vs={vs} ps={ps} class=2 depthOnly=0 material=0 materialReason=2 materialRefusal=screenProof hr=0x00000001 stage=0 count=7"
        record={"schema":1,"mode":"coverage_only","source_commit":"d"*40,"logs":{
            "trial.ngx-refusals.log":["present=60 total=9 overflow=2",line],
            "trial.ngx-trial.log":[f"rejected_vs_reason_2_sha_{unknown} pid=1 tid=2 value=0x00000001"]}}
        source,targets,evidence=audit.report_targets(record)
        self.assertEqual(source,"d"*40)
        self.assertEqual({k:v[1] for k,v in targets.items()},{vs:"vertex",ps:"pixel",unknown:"vertex"})
        self.assertEqual(evidence["sampled_refusal_counts_by_shader"],{vs:7,ps:7,unknown:0})
        early=f"vs={unknown} ps={ps} class=0 depthOnly=0 material=0 materialReason=0 materialRefusal=none hr=0x00000001 stage=3 count=5"
        record["logs"]["trial.ngx-refusals.log"]=["present=60 total=14 overflow=2",line,early]
        _,_,evidence=audit.report_targets(record)
        self.assertEqual(evidence["sampled_refusal_counts_by_shader"],{vs:7,ps:12,unknown:5})
        record["logs"]["trial.ngx-refusals.log"].append(line)
        with self.assertRaises(ValueError):audit.report_targets(record)

    def test_current_runtime_refusal_format_and_empty_campaign(self):
        vs,ps="a"*64,"b"*64
        row=f"vs={vs} ps={ps} class=0 vertexReason=3 vertexReasonName=layout depthOnly=0 material=0 materialReason=0 materialRefusal=none hr=0x80070057 stage=5 reason=frame_identity count=7"
        record={"schema":1,"mode":"coverage_only","source_commit":"d"*40,"logs":{
            "trial.ngx-refusals.log":["present=60 total=7 overflow=0",row],"trial.ngx-trial.log":[]}}
        _,targets,evidence=audit.report_targets(record)
        self.assertEqual(set(targets),{vs,ps})
        self.assertEqual(evidence["refusal_format"],"current")
        for bad in (row.replace("reason=frame_identity","reason=raster_witness"),row.replace("vertexReasonName=layout","vertexReasonName=none")):
            record["logs"]["trial.ngx-refusals.log"][1]=bad
            with self.assertRaises(ValueError):audit.report_targets(record)
        record["logs"]["trial.ngx-refusals.log"]=["present=60 total=0 overflow=0"]
        self.assertEqual(audit.report_targets(record,allow_empty=True)[1],{})
        with self.assertRaises(ValueError):audit.report_targets(record)

    def test_archived_water_mask(self):
        vs="131e8014d9cadc879a8360604a022d6f3ff441398b16f7c5ce7c4120bf49073c"
        ps="89dc982887cfe6bb1f73fef0e83fcbbc8316cd425065619e2b138c87db881ba0"
        marker=f"cw_p0021_i0021_c0077_t0077_v00_o0_r0_w0000_n0000_f0_vs_{vs}_ps_{ps} pid=1 tid=2 value=0x80070057"
        record={"schema":1,"mode":"coverage_only","source_commit":"d"*40,"logs":{
            "trial.ngx-refusals.log":["present=60 total=0 overflow=0"],
            "trial.ngx-trial.log":[],"trial.ngx-jitter.log":[marker]}}
        _,targets,evidence=audit.report_targets(record)
        self.assertEqual(set(targets),{vs,ps})
        example=evidence["camera_witness_examples"][0]
        self.assertEqual(example["category"],"combined_xy_difference")
        self.assertEqual(example["differing_word_indices"]["projection"],[120,125])
        self.assertEqual(example["differing_word_indices"]["combined"],[176,177,178,180,181,182])
        self.assertFalse(example["combined_zw_difference"])
        self.assertFalse(example["equivalence_proven"])
        self.assertFalse(example["temporal_consumer"])
        for old,new,category in [
            ("c0077","c0100","depth_w_or_other_projection_difference"),
            ("v00","v01","viewport_origin_or_view_difference"),
            ("c0077","c0000","standalone_projection_or_inverse_difference")]:
            e=audit.camera_witness_examples({"trial.ngx-jitter.log":[marker.replace(old,new)]})[0]
            self.assertEqual(e["category"],category)
            self.assertFalse(e["equivalence_proven"])
        for bad in [marker.replace("v00","v40"),marker.replace("o0","o8"),marker.replace("c0077","czzzz")]:
            with self.assertRaises(ValueError):
                audit.camera_witness_examples({"trial.ngx-jitter.log":[bad]})
        self.assertEqual(audit.camera_witness_examples({}),[])

    def test_exact_stage_target_set_and_provenance(self):
        self.assertEqual(len(audit.TARGETS), 5)
        self.assertEqual(sum(stage == "pixel" for _, stage in audit.TARGETS.values()), 2)
        self.assertEqual(sum(stage == "vertex" for _, stage in audit.TARGETS.values()), 3)
        self.assertTrue(all(len(sha) == 64 and int(sha, 16) >= 0 for sha in audit.TARGETS))
        resources = iter(())
        with patch.object(audit, "archive_resources", return_value=resources) as archive, \
             patch.object(audit, "native_temporal_disassembly", return_value={"matches": [], "activation_allowed": False}) as disassemble:
            report = audit.extract(Path("shadersobj.fat"))
        archive.assert_called_once_with(Path("shadersobj.fat"))
        disassemble.assert_called_once_with(resources, targets=audit.TARGETS)
        self.assertEqual(report["source_trial_commit"], audit.SOURCE_COMMIT)
        self.assertEqual(report["requested_sha256"], sorted(audit.TARGETS))
        self.assertFalse(report["activation_allowed"])


if __name__ == "__main__":
    unittest.main()
