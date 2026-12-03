import unittest
from analyze_fc4hook_natives import analyze, MAX_BYTES

class NativeDumpTests(unittest.TestCase):
    def test_names_not_semantics(self):
        a = analyze(b"C CAPI_Player.SetPlayerFOV\r\nC CAPI_Player.SetPlayerNearFOV\nL GetRenderResolution\n? GetCamera\nC SetHudVisible\nC CAPI_Player.SetPlayerFOV\n")
        self.assertEqual(a["unique_names"], 5)
        self.assertEqual(a["known_source_functions"]["CAPI_Player.SetPlayerNearFOV"], "C")
        self.assertIsNone(a["known_source_functions"]["CAPI_Player.GetPlayerFOV"])
        self.assertEqual(a["candidate_groups"]["resolution_viewport"], [{"name":"GetRenderResolution","kind":"L"}])
        self.assertFalse(a["internal_resolution_control_verified"])
        self.assertFalse(a["activation_allowed"])
    def test_conflicting_and_malformed(self):
        for raw in (b"C SetHudVisible\nL SetHudVisible\n", b"wrong", b"", b"C Bad\x00Name\n", b"x"*(MAX_BYTES+1)):
            with self.subTest(raw=raw[:32]), self.assertRaises(ValueError):
                analyze(raw)
    def test_ads_candidates_only(self):
        a=analyze(b'C CAPI_Player.SetAimSensitivity\nL IsAiming\nC SetHudVisible\n')
        self.assertEqual([x['name'] for x in a['candidate_groups']['aim_input']],['CAPI_Player.SetAimSensitivity','IsAiming'])
        self.assertFalse(a['signatures_verified'])
        self.assertFalse(a['activation_allowed'])
    def test_unusual_keys_not_callable(self):
        a = analyze(b"C CAPI_Player.GetPlayerFOV\nL table.with-hyphen\n")
        self.assertEqual(a["nonidentifier_rows_ignored"],1)
        self.assertEqual(a["unique_names"],1)

if __name__ == "__main__":
    unittest.main()
