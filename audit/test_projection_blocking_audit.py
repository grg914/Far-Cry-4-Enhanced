import unittest
from pathlib import Path
from unittest.mock import patch

import projection_blocking_audit as audit


class ProjectionBlockingAuditTests(unittest.TestCase):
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
