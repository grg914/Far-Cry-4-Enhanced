import tempfile
import unittest
from pathlib import Path
from private_ngx_trial import NAMES, RECEIPT, install, uninstall

class PrivateTrialTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.folder = Path(self.tmp.name)/"game"
        self.payload = Path(self.tmp.name)/"build"
        self.folder.mkdir()
        self.payload.mkdir()
        for name in NAMES:
            (self.payload/name).write_bytes(name.encode())

    def check(self, folder):
        return {"static_checks_pass": True}

    def test_roundtrip(self):
        install(self.folder,self.payload,self.check)
        self.assertTrue((self.folder/RECEIPT).exists())
        result = uninstall(self.folder)
        self.assertEqual(set(result["removed"]),set(NAMES))
        self.assertFalse(result["retained"])
        self.assertEqual(list(self.folder.iterdir()),[])

    def test_conflict_and_failed_preflight(self):
        (self.folder/"dxgi.dll").write_bytes(b"original")
        with self.assertRaises(ValueError):
            install(self.folder,self.payload,self.check)
        self.assertEqual((self.folder/"dxgi.dll").read_bytes(),b"original")
        (self.folder/"dxgi.dll").unlink()
        with self.assertRaises(ValueError):
            install(self.folder,self.payload,lambda _: {"static_checks_pass":False})
        self.assertEqual(list(self.folder.iterdir()),[])

    def test_changed_file_retained(self):
        install(self.folder,self.payload,self.check)
        (self.folder/NAMES[0]).write_bytes(b"changed")
        result = uninstall(self.folder)
        self.assertEqual(result["retained"],[NAMES[0]])
        self.assertTrue((self.folder/RECEIPT).exists())
        self.assertEqual((self.folder/NAMES[0]).read_bytes(),b"changed")

if __name__ == "__main__":
    unittest.main()
