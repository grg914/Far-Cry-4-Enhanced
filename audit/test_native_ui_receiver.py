import struct
import unittest
from native_ui_receiver import inventory,pe_layout

def fixture():
    d=bytearray(0xa00);d[:2]=b"MZ";struct.pack_into("<I",d,0x3c,0x80)
    d[0x80:0x84]=b"PE\0\0";struct.pack_into("<HHIIIHH",d,0x84,0x8664,3,0,0,0,240,0)
    opt=0x98;struct.pack_into("<H",d,opt,0x20b);struct.pack_into("<II",d,opt+56,0x4000,0x200)
    struct.pack_into("<I",d,opt+108,16);struct.pack_into("<II",d,opt+112+24,0x3000,12)
    for i,(name,va,raw,flags) in enumerate(((b".text",0x1000,0x200,0x60000020),(b".rdata",0x2000,0x400,0x40000040),(b".pdata",0x3000,0x600,0x40000040))):
        p=opt+240+40*i;d[p:p+len(name)]=name
        struct.pack_into("<IIII",d,p+8,0x200,va,0x200,raw);struct.pack_into("<I",d,p+36,flags)
    d[0x420:0x42c]=b"DataOptions\0"
    wide="SaveOptionData".encode("utf-16le")+b"\0\0";d[0x450:0x450+len(wide)]=wide
    d[0x210:0x213]=b"\x48\x8d\x0d";struct.pack_into("<i",d,0x213,0x2020-0x1017)
    d[0x220:0x223]=b"\x4c\x8b\x05";struct.pack_into("<i",d,0x223,0x2050-0x1027)
    struct.pack_into("<III",d,0x600,0x1010,0x1030,0x2080)
    return bytes(d)
class ReceiverTests(unittest.TestCase):
    def test_candidates(self):
        report=inventory(fixture())
        self.assertFalse(report["native_binding_verified"])
        self.assertFalse(report["matches_known_fc64"])
        self.assertFalse(report["deployment_allowed"])
        a=next(x for x in report["hits"] if x["term"]=="DataOptions")
        self.assertEqual(a["rva"],0x2020)
        self.assertTrue(a["nul_terminated"])
        self.assertTrue(a["identifier_boundary"])
        self.assertEqual(report["co_reference_candidates"],[{"exception_range":[0x1010,0x1030],"terms":["DataOptions","SaveOptionData"],"reference_rvas":[0x1010,0x1020]}])
        self.assertEqual(a["references"],[{"rva":0x1010,"pattern":"lea","section":".text","exception_range":[0x1010,0x1030]}])
        b=next(x for x in report["hits"] if x["term"]=="SaveOptionData")
        self.assertEqual(b["encoding"],"utf-16le")
        self.assertEqual(b["references"][0]["rva"],0x1020)
    def test_substring_not_grouped(self):
        d=bytearray(fixture());d[0x41f]=ord("X")
        report=inventory(d)
        a=next(x for x in report["hits"] if x["term"]=="DataOptions")
        self.assertFalse(a["identifier_boundary"])
        self.assertEqual(report["co_reference_candidates"],[])
    def test_invalid_layout(self):
        d=bytearray(fixture());struct.pack_into("<I",d,0x98+240+40+12,0x1000)
        with self.assertRaisesRegex(ValueError,"overlapping"):pe_layout(d)
        with self.assertRaises(ValueError):pe_layout(fixture()[:0x300])
    def test_no_boundary_proof(self):
        d=bytearray(fixture());d[0x210]=0x90
        a=next(x for x in inventory(d)["hits"] if x["term"]=="DataOptions")
        self.assertEqual(a["references"],[])
if __name__=="__main__":unittest.main()
