import struct
import sys
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"menu"))
from avm1_module_fixture import tag,transplant,layout,index,STUB_MARKER

NAME=b"__Packages.FC4EnhancedFpsRow"
SYMBOLS=b"FC4EnhancedFpsRow\0FC4CreateFpsRowController\0bindFocusedWidget\0setValueChangeFunction\0sLocCurrentValues\0"
def ident(i):return struct.pack("<H",i)
def sprite(i):return tag(39,ident(i)+b"\x00\x00"+tag(0,b""))
def export(i,name):return tag(56,b"\x01\x00"+ident(i)+name+b"\0")
def init(i,data):return tag(59,ident(i)+data)
def movie(tags):
    body=b"\x08\x00\x00\x18\x01\x00"+tags+tag(1,b"")+tag(0,b"")
    return b"FWS\x08"+struct.pack("<I",len(body)+8)+body
def module(i=1):return movie(sprite(i)+export(i,NAME)+init(i,SYMBOLS))
def host(i=7,marker=STUB_MARKER):
    return movie(sprite(2)+export(2,b"Other")+init(2,b"\0")+
        sprite(i)+export(i,NAME)+init(i,marker)+tag(12,b"\0"))
class RelocationTests(unittest.TestCase):
    def test_relocate(self):
        src=module();dst=host()
        merged,report=transplant(src,dst)
        self.assertEqual(report["source_character_id"],1)
        self.assertEqual(report["host_character_id"],7)
        self.assertTrue(report["initializer_bytes_identical"])
        self.assertFalse(report["deployable"])
        _,_,before=layout(dst);_,_,after=layout(merged)
        self.assertEqual([x[:2] for x in before if x[0]!=59],
                         [x[:2] for x in after if x[0]!=59])
        self.assertEqual(after[2][:2],before[2][:2])
        self.assertEqual(index(after)[3][1],ident(7)+SYMBOLS)
        self.assertNotIn(STUB_MARKER,merged)
    def test_refuse_unexpected(self):
        with self.assertRaisesRegex(ValueError,"stub marker"):transplant(module(),host(marker=b"not a stub\0"))
        with self.assertRaisesRegex(ValueError,"duplicate"):transplant(module(),host(i=2))
        with self.assertRaisesRegex(ValueError,"unsupported compiler tag"):transplant(module(),movie(tag(69,b"\0"*4)))
        with self.assertRaises(ValueError):transplant(module()[:-1],host())
        with self.assertRaisesRegex(ValueError,"stub marker"):transplant(module(),module())
if __name__=="__main__":unittest.main()
