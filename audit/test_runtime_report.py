import struct
import unittest
from analyze_runtime_report import analyze

SHA = "0512721bb227d75f92113cc1cd2f873ff268d2fc6a7dbe6adc2f60f6b63cd696"
def desc(w, h, samples=1):
    return {"width": w, "height": h, "samples": samples, "format": 10}

def report():
    return {"schema": 1, "diagnostic_only": True, "constant_state": 3,
            "constant_sample": {"sha256": SHA, "hex": struct.pack("<28f", *range(28)).hex()},
            "frames": [{"sha256": SHA, "match": 1, "inputs": [desc(128, 72) for _ in range(5)],
                        "output": desc(128, 72), "depth_attachment": desc(0, 0, 0),
                        "backbuffer": desc(192, 108)}]}

class TestReport(unittest.TestCase):
    def test_decode(self):
        x = analyze(report(), {SHA})
        self.assertEqual(x["frames"][0]["geometry"], "smaller_candidate")
        self.assertEqual(x["constant_words"]["jitter_words"], [16.,17.,18.,19.])
        self.assertFalse(x["activation_allowed"])
    def test_bad_sample(self):
        x = report(); x["constant_sample"]["hex"] = "ff"
        with self.assertRaises(ValueError): analyze(x, {SHA})
    def test_mismatch(self):
        x = report(); x["frames"][0]["inputs"][1] = desc(64, 36)
        self.assertEqual(analyze(x, {SHA})["frames"][0]["geometry"], "inconsistent")
    def test_unverified_layout(self):
        with self.assertRaises(ValueError): analyze(report(), set())
    def test_no_capture(self):
        x = report(); x["constant_state"] = 0; x["constant_sample"] = None
        self.assertIsNone(analyze(x, {SHA})["constant_words"])

if __name__ == "__main__":
    unittest.main()
