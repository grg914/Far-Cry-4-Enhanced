import hashlib
import json
import tempfile
import unittest
from pathlib import Path
from diagnostic_session import NAMES, RECEIPT, install, uninstall, trigger, marker_for

class TestSession(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.kit=Path(self.tmp.name)/"kit"; self.kit.mkdir()
        self.bin=Path(self.tmp.name)/"bin"; self.bin.mkdir()
        self.original=self.bin/"FC64.dll"; self.original.write_bytes(b"original")
        hashes={}
        for name in NAMES:
            data=name.encode()
            (self.kit/name).write_bytes(data); hashes[name]=hashlib.sha256(data).hexdigest()
        (self.kit/"manifest.json").write_text(json.dumps({"schema":1,"diagnostic_only":True,"files":hashes}))
    def install(self):
        return install(self.bin,self.kit,lambda _:{"static_checks_pass":True})
    def test_roundtrip(self):
        self.install()
        self.assertEqual(len(uninstall(self.bin)["removed"]),3)
        self.assertEqual(list(self.bin.iterdir()),[self.original])
        self.assertEqual(self.original.read_bytes(),b"original")
    def test_conflict(self):
        p=self.bin/"D3D11.DLL"; p.write_bytes(b"existing")
        with self.assertRaises(ValueError): self.install()
        self.assertEqual(p.read_bytes(),b"existing")
        self.assertFalse((self.bin/RECEIPT).exists())
    def test_changed(self):
        self.install()
        p=self.bin/NAMES[0]; p.write_bytes(b"changed")
        self.assertEqual(uninstall(self.bin)["retained"],[NAMES[0]])
        self.assertEqual(p.read_bytes(),b"changed")
        self.assertTrue((self.bin/RECEIPT).exists())
    def test_manifest(self):
        (self.kit/NAMES[0]).write_bytes(b"bad")
        with self.assertRaises(ValueError): self.install()
        self.assertFalse((self.bin/RECEIPT).exists())
    def test_trigger(self):
        output=self.bin/"capture.json"
        trigger(output)
        self.assertTrue(marker_for(output).is_file())
        self.assertFalse(output.exists())
        with self.assertRaises(FileExistsError): trigger(output)
    def test_trigger_existing_report(self):
        output=self.bin/"capture.json";output.write_text("existing")
        with self.assertRaises(ValueError): trigger(output)
        self.assertFalse(marker_for(output).exists())
    def test_preflight(self):
        with self.assertRaises(ValueError): install(self.bin,self.kit,lambda _:{"static_checks_pass":False})
        self.assertFalse((self.bin/RECEIPT).exists())
if __name__=="__main__":
    unittest.main()
