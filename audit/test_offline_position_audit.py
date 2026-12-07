import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import zipfile
import offline_position_audit as audit


class OfflinePositionAuditTests(unittest.TestCase):
    def report(self):
        return {"schema": 1, "scope": "private_exact_temporal_disassembly",
                "private_original_disassembly": True, "matches": [
                    {"sha256": audit.TARGET, "role": "camera", "stage": "vertex",
                     "status": "ready", "assembly": "synthetic private text"}]}

    def test_exact_identity(self):
        r = self.report()
        self.assertEqual(audit.select_camera(r), b"synthetic private text")
        for key, value in (("sha256", "a"*64), ("stage", "pixel"), ("status", "failed"),
                           ("assembly", "\0"), ("role", "other")):
            r = self.report()
            r["matches"][0][key] = value
            with self.assertRaises(ValueError):
                audit.select_camera(r)
        r = self.report()
        r["matches"].append(dict(r["matches"][0]))
        with self.assertRaises(ValueError):
            audit.select_camera(r)

    def test_private_zip(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "private.zip"
            with zipfile.ZipFile(p, "w") as z:
                z.writestr("nested/static.json", json.dumps(self.report()))
            report, digest = audit.read_report(p)
            self.assertEqual(report, self.report())
            self.assertEqual(len(digest), 64)
            with zipfile.ZipFile(p, "a") as z:
                z.writestr("another.json", json.dumps(self.report()))
            with self.assertRaises(ValueError):
                audit.read_report(p)

    def test_blocking_replay_exact_batch(self):
        r = self.report()
        r["matches"] = [{"sha256": sha, "role": role, "stage": "vertex",
                         "status": "ready", "assembly": "synthetic private text "+role}
                        for sha, role in audit.BLOCKING_VERTICES.items()]
        result = {"available": True, "failure": 0, "header_class": 2,
                  "cb0_rows": [8, 39, 44, 45, 46, 47],
                  "failure_byte_offset": 0, "other_output_rows": [39]}
        with patch("offline_position_audit.subprocess.run") as run:
            run.return_value.stdout = json.dumps(result).encode()
            derived = audit.analyze_blocking(r, "a"*64, "analyzer")
            self.assertEqual(run.call_count, 4)
            self.assertTrue(derived["all_projection_rows_observed"])
            self.assertTrue(all(x["position_dependencies"]["other_outputs_invariant"] for x in derived["matches"]))
            self.assertTrue(all(c.args[0][-1]=="--vertex-details" for c in run.call_args_list))
            self.assertFalse(derived["activation_allowed"])
            self.assertNotIn("synthetic private text", json.dumps(derived))
            r["matches"].pop()
            run.reset_mock()
            with self.assertRaises(ValueError):
                audit.analyze_blocking(r, "a"*64, "analyzer")
            run.assert_not_called()

    def test_domain_replay_exact_and_invariant(self):
        r = self.report()
        r["matches"] = [{"sha256": sha, "role": role, "stage": "domain",
                         "status": "ready", "assembly": "synthetic private domain text "+role}
                        for sha, role in audit.TREE_DOMAINS.items()]
        result = {"available": True, "failure": 0, "header_class": 4,
                  "cb0_rows": [8,44,45,46,47], "failure_byte_offset": 0,
                  "other_output_rows": [8,46,47], "other_outputs_invariant": True}
        with patch("offline_position_audit.subprocess.run") as run:
            run.return_value.stdout = json.dumps(result).encode()
            derived = audit.analyze_tree_domains(r, "a"*64, "analyzer")
            self.assertEqual(run.call_count, 5)
            self.assertTrue(derived["all_position_policies_satisfied"])
            self.assertTrue(all(c.args[0][-1]=="--domain-details" for c in run.call_args_list))
            self.assertFalse(derived["activation_allowed"])
            self.assertNotIn("synthetic private domain", json.dumps(derived))
            for changed in (44,45,53):
                unsafe = dict(result, other_output_rows=[changed], other_outputs_invariant=False)
                run.return_value.stdout = json.dumps(unsafe).encode()
                self.assertFalse(audit.analyze_tree_domains(r,"a"*64,"analyzer")["all_position_policies_satisfied"])
                run.return_value.stdout = json.dumps(dict(unsafe,other_outputs_invariant=True)).encode()
                with self.assertRaises(ValueError):
                    audit.analyze_tree_domains(r,"a"*64,"analyzer")
            run.return_value.stdout = json.dumps(dict(result,cb0_rows=[8,39,44,45,46,47])).encode()
            self.assertFalse(audit.analyze_tree_domains(r,"a"*64,"analyzer")["all_position_policies_satisfied"])
            run.reset_mock()
            r["matches"][0]["stage"]="vertex"
            with self.assertRaises(ValueError):
                audit.analyze_tree_domains(r,"a"*64,"analyzer")
            run.assert_not_called()

    def test_metadata_only(self):
        result = {"available": True, "failure": 0, "header_class": 2,
                  "cb0_rows": [44, 45, 46, 47]}
        with patch("offline_position_audit.subprocess.run") as run:
            run.return_value.stdout = json.dumps(result).encode()
            derived = audit.analyze(self.report(), "a"*64, "analyzer")
        self.assertTrue(derived["current_projection_rows_all_observed"])
        self.assertFalse(derived["actual_raster_projection_verified"])
        self.assertFalse(derived["activation_allowed"])
        self.assertNotIn("synthetic private text", json.dumps(derived))
        for key, value in (("failure", 7), ("cb0_rows", [44, 44]), ("header_class", 0),
                           ("available", 1), ("cb0_rows", [58])):
            bad = dict(result, **{key: value})
            with self.assertRaises(ValueError):
                audit.validate_result(bad)
        self.assertEqual(audit.validate_result({"available": False, "failure": 7,
                         "header_class": 2, "cb0_rows": []})["failure"], 7)


if __name__ == "__main__":
    unittest.main()
