import hashlib
import json
import os
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch
import private_runtime_preflight as p

def dll(machine=0x8664,magic=0x20b,flags=0x2000):
    b=bytearray(256);b[:2]=b"MZ";struct.pack_into("<I",b,60,64)
    b[64:68]=b"PE\0\0";struct.pack_into("<H",b,68,machine)
    struct.pack_into("<HHH",b,84,0xf0,flags,magic)
    return bytes(b)

class PreflightTests(unittest.TestCase):
    def test_import_inventory(self):
        audit=json.loads(Path(__file__).with_name("nvidia-private-runtime-2026-12-03.json").read_text())
        files=audit["static_dependency_audit"]["files"]
        base={x for n in p.BASE for x in files[n]["imports"]}
        full={x for n in p.BASE+p.REFLEX for x in files[n]["imports"]}
        self.assertEqual(base,full)
        self.assertEqual(set(p.SYSTEM_DLLS)-{"ucrtbase.dll"},base-set(p.UCRT_CONTRACTS))
        self.assertEqual(set(p.UCRT_CONTRACTS),{x for x in base if x.startswith("api-ms-win-crt-")})
        self.assertEqual(files["sl.common.dll"]["delay_imports"],["nvlowlatencyvk.dll"])
    def test_headers(self):
        with tempfile.TemporaryDirectory() as t:
            f=Path(t)/"candidate.dll"
            self.assertEqual(p.system_dll_status(f),"missing")
            for data in (b"",dll(0x14c),dll(magic=0x10b),dll(flags=0),dll()[:78]):
                f.write_bytes(data)
                self.assertEqual(p.system_dll_status(f),"not_amd64_pe_dll")
            f.write_bytes(dll());self.assertEqual(p.system_dll_status(f),"present_amd64_pe_header")
    def test_read_only_report_and_refusals(self):
        with tempfile.TemporaryDirectory() as t:
            root=Path(t);payload=root/"payload";payload.mkdir()
            sys=root/"system";sys.mkdir()
            data={name:name.encode() for name in p.BASE+p.REFLEX}
            pins={name:{"bytes":len(b),"sha256":hashlib.sha256(b).hexdigest()} for name,b in data.items()}
            for name in p.SYSTEM_DLLS:(sys/name).write_bytes(dll())
            for name in p.BASE:(payload/name).write_bytes(data[name])
            with patch("private_runtime_preflight.PINS",pins):
                result=p.inspect(payload,sys)
                self.assertTrue(result["system_file_prerequisite_headers_present"])
                self.assertFalse(result["deployable"])
                self.assertFalse(result["dependency_closure_verified"])
                self.assertFalse(result["authenticode_verified"])
                self.assertEqual(set(x.name for x in payload.iterdir()),set(p.BASE))
                (sys/"msvcp140.dll").unlink()
                result=p.inspect(payload,sys)
                self.assertFalse(result["system_file_prerequisite_headers_present"])
                self.assertEqual(result["system_directory_file_headers"]["msvcp140.dll"],"missing")
                (payload/"sl.dlss_nr.dll").write_bytes(b"excluded")
                with self.assertRaisesRegex(ValueError,"unexpected payload"):p.inspect(payload,sys)
                (payload/"sl.dlss_nr.dll").unlink()
                with self.assertRaisesRegex(ValueError,"missing selected"):p.inspect(payload,sys,True)
                for name in p.REFLEX:(payload/name).write_bytes(data[name])
                self.assertEqual(set(p.inspect(payload,sys,True)["files"]),set(p.BASE+p.REFLEX))
                (payload/p.BASE[0]).write_bytes(b"x"*len(data[p.BASE[0]]))
                with self.assertRaisesRegex(ValueError,"hash"):p.inspect(payload,sys,True)
    @unittest.skipUnless(os.name=="nt","native Windows only")
    def test_actual_system_directory(self):
        sys=p.windows_system_directory()
        self.assertEqual(p.system_dll_status(sys/"kernel32.dll"),"present_amd64_pe_header")
        self.assertEqual(p.system_dll_status(sys/"ucrtbase.dll"),"present_amd64_pe_header")

if __name__=="__main__":unittest.main()
