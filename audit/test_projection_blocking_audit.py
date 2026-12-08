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
