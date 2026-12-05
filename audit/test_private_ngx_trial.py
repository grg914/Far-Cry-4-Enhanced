import tempfile
import json
import unittest
from pathlib import Path
from private_ngx_trial import NAMES, RECEIPT, MINHOOK_PIN, STREAMLINE_PIN, digest, load_build_receipt, install, uninstall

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

    def test_build_receipt(self):
        head = 'a'*40
        receipt = self.payload/'private-build-receipt.json'
        r = {'schema':1, 'scope':'private compilation only', 'source_commit':head,
             'minhook_commit':MINHOOK_PIN, 'streamline_headers_commit':STREAMLINE_PIN,
             'configuration':'Release x64','compiled':True,'game_verified':False,'deployable':False,
             'files':[{'name':n,'bytes':(self.payload/n).stat().st_size,'sha256':digest(self.payload/n)} for n in NAMES]}
        receipt.write_text(json.dumps(r),encoding='utf-8-sig')
        expected = load_build_receipt(self.payload,self.payload,head)
        self.assertEqual(set(expected),set(NAMES))
        with self.assertRaises(ValueError):load_build_receipt(self.payload,self.payload,'b'*40)
        (self.payload/NAMES[0]).write_bytes(b'changed')
        with self.assertRaises(ValueError):load_build_receipt(self.payload,self.payload,head)
        with self.assertRaises(ValueError):install(self.folder,self.payload,self.check,expected_hashes=expected)
        self.assertEqual(list(self.folder.iterdir()),[])
        (self.payload/NAMES[0]).write_bytes(NAMES[0].encode())
        r['files'][1]=r['files'][0]
        receipt.write_text(json.dumps(r),encoding='utf-8')
        with self.assertRaises(ValueError):load_build_receipt(self.payload,self.payload,head)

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
