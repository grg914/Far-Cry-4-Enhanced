import unittest
from fov_resource_activity import analyze,target_groups,HEADER,MAX_BYTES

class FovResourceActivityTests(unittest.TestCase):
    def test_exact_pinned_ids_and_observation_kinds(self):
        groups=target_groups()
        w=sorted(groups["viewmodel"])[0].encode()
        v=sorted(groups["vehicle"])[0].encode()
        m=sorted(groups["mount"])[0].encode()
        raw=b"\n".join([HEADER+b" fixture",w.upper()+b"  private/path.ark.fcb",
                       w+b"  [CEntityResource] (no path)",w+b"  [CEntityResource] (no path)",
                       v+b"  [PackageUse] ?  from FC64 +123",
                       m+b"  another/private/path   <- LocalMod",
                       b"ffffffffffffffff  unrelated",HEADER+b" fixture"])
        r=analyze(raw)
        self.assertEqual(r["header_count"],2)
        self.assertEqual(r["row_counts"],{"path_request":3,"resource_create":2,"package_event":1})
        self.assertEqual(r["groups"]["viewmodel"]["resource_created"],1)
        self.assertEqual(r["groups"]["viewmodel"]["path_requested"],1)
        self.assertEqual(r["groups"]["vehicle"]["resource_created"],0)
        self.assertEqual(r["groups"]["vehicle"]["package_event"],1)
        self.assertEqual(r["groups"]["mount"]["loose_mod_annotated"],1)
        self.assertFalse(r["winning_archive_verified"])
        self.assertFalse(r["effective_camera_verified"])
        self.assertNotIn("private/path",str(r))
        self.assertNotIn("LocalMod",str(r))

    def test_no_match_is_not_absence_proof(self):
        r=analyze(HEADER+b"\nffffffffffffffff  unrelated\n")
        self.assertEqual(sum(g["unique_observed_ids"] for g in r["groups"].values()),0)
        self.assertFalse(r["log_completeness_verified"])
        self.assertFalse(r["activation_allowed"])

    def test_bad_input(self):
        for raw in (b"",HEADER,HEADER+b"\ninvalid",
                    HEADER+b"\n0123456789abcdef  [unclosed",
                    HEADER+b"\n0123456789abcdef  bad\x00row",b"x"*(MAX_BYTES+1)):
            with self.subTest(size=len(raw)):
                with self.assertRaises(ValueError):analyze(raw)

if __name__=="__main__":unittest.main()
