import struct
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
import hashlib
from game_preflight import imports, inventory, inspect_pe, REQUIRED

def fixture(symbol=b"D3D11CreateDevice", delay=False, x86=False, library=b"d3d11.dll"):
    opt_size, dir_start = (224, 96) if x86 else (240, 112)
    d=bytearray(0x800)
    d[:2]=b"MZ"
    struct.pack_into("<I",d,0x3c,0x80)
    d[0x80:0x84]=b"PE\0\0"
    struct.pack_into("<HHIIIHH",d,0x84,0x14c if x86 else 0x8664,1,0,0,0,opt_size,0)
    opt=0x98
    struct.pack_into("<H",d,opt,0x10b if x86 else 0x20b)
    if x86:
        struct.pack_into("<I",d,opt+28,0x400000)
    else:
        struct.pack_into("<Q",d,opt+24,0x140000000)
    struct.pack_into("<I",d,opt+60,0x200)
    struct.pack_into("<I",d,opt+dir_start-4,16)
    struct.pack_into("<II",d,opt+dir_start+8*(13 if delay else 1),0x1000,64 if delay else 40)
    struct.pack_into("<IIII",d,opt+opt_size+8,0x600,0x1000,0x600,0x200)
    if delay:
        struct.pack_into("<8I",d,0x200,1,0x1080,0,0x10a0,0x10a0,0,0,0)
    else:
        struct.pack_into("<5I",d,0x200,0x10a0,0,0,0x1080,0x10a0)
    d[0x280:0x280+len(library)+1]=library+b"\0"
    struct.pack_into("<II" if x86 else "<QQ",d,0x2a0,0x10c0,0)
    d[0x2c2:0x2c2+len(symbol)]=symbol
    return bytes(d)

class Tests(unittest.TestCase):
    def test_native_build_pins_match(self):
        source=(Path(__file__).resolve().parent.parent/'native-runtime'/'game_build_guard.hpp').read_text(encoding='utf-8')
        self.assertIn('gameExeSha[]="'+REQUIRED['farcry4.exe']+'"',source)
        self.assertIn('gameDllSha[]="'+REQUIRED['fc64.dll']+'"',source)
    def test_normal(self):
        self.assertEqual(imports(fixture())[0]["symbols"],["D3D11CreateDevice"])
    def test_delay(self):
        self.assertTrue(imports(fixture(delay=True))[0]["delayed"])
    def test_bad(self):
        with self.assertRaises(ValueError): imports(fixture()[:0x300])
    def test_x86_normal_and_delay(self):
        for delay in (False,True):
            arch, items=inspect_pe(fixture(x86=True,delay=delay))
            self.assertEqual(arch,"x86")
            self.assertEqual(items[0]["symbols"],["D3D11CreateDevice"])
            self.assertEqual(items[0]["delayed"],delay)
    def test_mixed_architecture(self):
        with tempfile.TemporaryDirectory() as tmp:
            p=Path(tmp)
            original=fixture()
            (p/"FarCry4.exe").write_bytes(original)
            (p/"FC64.dll").write_bytes(original)
            (p/"Editor.dll").write_bytes(fixture(b"_CorDllMain",x86=True,library=b"mscoree.dll"))
            hashes={n:hashlib.sha256(original).hexdigest() for n in ("farcry4.exe","fc64.dll")}
            with patch("game_preflight.REQUIRED",hashes):
                x=inventory(p)
                self.assertTrue(x["static_checks_pass"])
                self.assertEqual(x["architectures"]["Editor.dll"],"x86")
                self.assertFalse(x["deployment_allowed"])
                (p/"Editor.dll").write_bytes(fixture(x86=True))
                self.assertFalse(inventory(p)["static_checks_pass"])
                (p/"Editor.dll").write_bytes(fixture(x86=True)[:0x300])
                self.assertFalse(inventory(p)["static_checks_pass"])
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
