import pathlib
import tempfile
import unittest
from correlate_shader_inventory import read_inventory, correlate

SHA = "a"*64
OTHER = "b"*64

class TestOfflineCorrelation(unittest.TestCase):
    def read(self, rows):
        with tempfile.TemporaryDirectory() as d:
            path = pathlib.Path(d)/"inventory.csv"
            path.write_text("sha256,match,bytes\n"+rows,encoding="ascii")
            return read_inventory(path)

    def test_creation_only(self):
        records = self.read(f"{SHA},1,112\n{SHA},1,112\n{OTHER},0,64\n")
        meta = {"sha256":SHA,"size":112,"stage":"pixel","bindings":[{"name":"CTemporalEffectsProvider"}]}
        result = correlate(records,[("original",[meta]),("library",[meta])],
                           {"shader_variants":[{"mode":10,"dxbc":{"sha256":SHA}}]})
        self.assertEqual(result["creation_records"],3)
        self.assertEqual(result["unique_created"],2)
        self.assertEqual(result["unique_identified"],1)
        self.assertEqual(result["unknown"],[OTHER])
        self.assertEqual(result["txaa_modes_created"],[10])
        self.assertFalse(result["runtime_usage_verified"])
        self.assertFalse(result["activation_allowed"])
        self.assertTrue(all(not x["runtime_usage_verified"] for x in result["shortlist"]))

    def test_bad_duplicate(self):
        with self.assertRaises(ValueError):
            self.read(f"{SHA},1,112\n{SHA},1,96\n")

    def test_bad_digest(self):
        with self.assertRaises(ValueError):
            self.read("bad,0,112\n")

    def test_bad_match(self):
        with self.assertRaises(ValueError):
            self.read(f"{SHA},3,112\n")

    def test_static_mismatch(self):
        with self.assertRaises(ValueError):
            correlate(self.read(f"{SHA},0,112\n"),[("original",[{"sha256":SHA,"size":96,"stage":"pixel"}])],
                      {"shader_variants":[]})

if __name__ == "__main__":
    unittest.main()
