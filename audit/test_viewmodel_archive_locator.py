import tempfile,struct,unittest
from pathlib import Path
from viewmodel_archive_locator import scan,target_keys

class ViewmodelLocatorTests(unittest.TestCase):
    def test_saved_keys(self):
        self.assertEqual(len(target_keys()),46)
    def test_scan_and_unsupported(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            raw=struct.pack('<6I',0x46415432,9,0,0,0,1)+struct.pack('<5I',1,2,5,3,4)+bytes(8)
            (root/'stock.fat').write_bytes(raw)
            (root/'unsupported.fat').write_bytes(bytes(32))
            report=scan(root,{'0000000100000002','0000000100000003'})
            self.assertEqual(report['matches']['0000000100000002'],[{'archive':'stock.fat','flags':5,'offset':12,'stored_bytes':4}])
            self.assertEqual(report['not_found'],['0000000100000003'])
            self.assertEqual(len(report['errors']),1)
            self.assertFalse(report['complete_supported_index_scan'])
            self.assertFalse(report['payload_read'])
            self.assertFalse(report['engine_precedence_verified'])
if __name__=='__main__':unittest.main()
