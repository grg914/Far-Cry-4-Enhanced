import unittest
from unittest.mock import patch
from pathlib import Path
from tree_followup_audit import extract, TREE_STAGES, TREE_VERTICES, BLOCKING_VERTICES

class TreeFollowupTests(unittest.TestCase):
    def test_exact_targets_and_prior_resource(self):
        sha=next(iter(TREE_STAGES))
        role,stage,key=TREE_STAGES[sha]
        fixture={"matches":[{"sha256":sha,"resource":key}]}
        with patch("tree_followup_audit.archive_resources",return_value=[]) as resources, \
             patch("tree_followup_audit.native_temporal_disassembly",return_value=fixture) as dis:
            self.assertIs(extract(Path("fixture.fat")),fixture)
            resources.assert_called_once_with(Path("fixture.fat"))
            targets=dis.call_args.kwargs["targets"]
            self.assertEqual(set(targets),set(TREE_STAGES)|set(TREE_VERTICES)|set(BLOCKING_VERTICES))
            self.assertEqual(len(targets),14)
            self.assertEqual(targets[sha],(role,stage))
            self.assertTrue(fixture["matches"][0]["prior_resource_matches"])
            fixture["matches"][0]["resource"]="alias"
            extract(Path("fixture.fat"))
            self.assertFalse(fixture["matches"][0]["prior_resource_matches"])

if __name__=="__main__":
    unittest.main()
