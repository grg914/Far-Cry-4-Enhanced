import struct
import tempfile
import unittest
from pathlib import Path
from game_preflight import imports, inventory

def fixture(symbol=b"D3D11CreateDevice", delay=False):
    d=bytearray(0x800)
    d[:2]=b"MZ"
    struct.pack_into("<I",d,0x3c,0x80)
    d[0x80:0x84]=b"PE\0\0"
    struct.pack_into("<HHIIIHH",d,0x84,0x8664,1,0,0,0,240,0)
    opt=0x98
    struct.pack_into("<H",d,opt,0x20b)
    struct.pack_into("<Q",d,opt+24,0x140000000)
    struct.pack_into("<I",d,opt+60,0x200)
    struct.pack_into("<I",d,opt+108,16)
    struct.pack_into("<II",d,opt+112+8*(13 if delay else 1),0x1000,64 if delay else 40)
    struct.pack_into("<IIII",d,opt+240+8,0x600,0x1000,0x600,0x200)
    if delay:
        struct.pack_into("<8I",d,0x200,1,0x1080,0,0x10a0,0x10a0,0,0,0)
    else:
        struct.pack_into("<5I",d,0x200,0x10a0,0,0,0x1080,0x10a0)
    d[0x280:0x28a]=b"d3d11.dll\0"
    struct.pack_into("<QQ",d,0x2a0,0x10c0,0)
    d[0x2c2:0x2c2+len(symbol)]=symbol
    return bytes(d)

class Tests(unittest.TestCase):
    def test_normal(self):
        self.assertEqual(imports(fixture())[0]["symbols"],["D3D11CreateDevice"])
    def test_delay(self):
        self.assertTrue(imports(fixture(delay=True))[0]["delayed"])
    def test_bad(self):
        with self.assertRaises(ValueError): imports(fixture()[:0x300])
    def test_inventory(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)
            (p/"FC64.dll").write_bytes(fixture(b"D3D11Other"))
            (p/"d3d11.dll").write_bytes(fixture())
            x=inventory(p)
            self.assertFalse(x["static_checks_pass"])
            self.assertFalse(x["deployment_allowed"])
            self.assertEqual(x["unsupported_imports"][0]["symbol"],"D3D11Other")
            self.assertEqual(x["conflicts"],["d3d11.dll"])
if __name__=="__main__":
    unittest.main()
