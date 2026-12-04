import pathlib,runpy,unittest
from unittest.mock import patch
class PortableScanTests(unittest.TestCase):
    def test_scan_import_does_not_load_external_lzo(self):
        with patch('ctypes.CDLL',side_effect=AssertionError('unexpected native DLL')):
            module=runpy.run_path(str(pathlib.Path(__file__).with_name('scan_patch.py')))
            self.assertEqual(module['decompress'](bytes([21])+b'abcd'+bytes([17,0,0]),4),b'abcd')
            with self.assertRaises(ValueError):module['decompress'](b'bad',4)
if __name__=='__main__':unittest.main()
