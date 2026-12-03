import struct
import unittest
import zlib
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"menu"))
from compile_avm1 import inspect,normalize,wrapped_source,SOURCE,CLASS_NAME

def tag(kind,data=b""):
    return (struct.pack("<H",(kind<<6)|len(data)) if len(data)<63 else
            struct.pack("<HI",(kind<<6)|63,len(data)))+data

def fixture(extra=b""):
    # Synthetic structure/symbol fixture, NOT executable bytecode.
    symbols=b"\0".join(x.encode() for x in
        (CLASS_NAME,"FC4CreateFpsRowController","bindFocusedWidget","setValueChangeFunction","sLocCurrentValues"))+b"\0"
    body=b"\x08\x00\x00\x18\x01\x00"+tag(59,b"\x01\x00"+symbols)+extra+tag(0)
    return b"FWS\x08"+struct.pack("<I",len(body)+8)+body

class Avm1CompileTests(unittest.TestCase):
    def test_wrapper(self):
        source=SOURCE.read_text(encoding="utf-8")
        wrapper=wrapped_source(source)
        self.assertIn("class FC4EnhancedFpsRow {",wrapper)
        self.assertIn("static function FC4CreateFpsRowController(",wrapper)
        self.assertEqual(wrapper.count("function FC4CreateFpsRowController("),1)
        with self.assertRaises(ValueError):wrapped_source("unexpected")
    def test_structure(self):
        raw=fixture()
        normalized,report=inspect(raw)
        self.assertEqual(normalized,raw)
        self.assertEqual(report["version"],8)
        self.assertFalse(report["execution_verified"])
        self.assertFalse(report["deployable"])
        cws=b"CWS"+raw[3:8]+zlib.compress(raw[8:])
        self.assertEqual(normalize(cws),raw)
        with self.assertRaises(ValueError):normalize(cws+b"trailing")
        with self.assertRaises(ValueError):inspect(raw[:-1])
        with self.assertRaises(ValueError):inspect(raw[:3]+b"\x09"+raw[4:])
    def test_reject_external_and_avm2(self):
        for kind in (57,71,72,82):
            with self.assertRaisesRegex(ValueError,"external assets or AVM2"):inspect(fixture(tag(kind,b"x")))
        with self.assertRaisesRegex(ValueError,"AVM2"):inspect(fixture(tag(69,struct.pack("<I",8))))
    def test_symbol_sanity(self):
        raw=fixture().replace(b"bindFocusedWidget",b"missingSymbolHere")
        with self.assertRaisesRegex(ValueError,"symbols absent"):inspect(raw)
if __name__=="__main__":unittest.main()
