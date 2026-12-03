import struct
import sys
import unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"menu"))
from feu_class_preview import build_preview,verified_preview,check_host,original_uef,ORIGINALS,MODULE_SHA256
from compile_avm1 import digest
from unittest.mock import patch
from avm1_module_fixture import tag
from test_avm1_module_fixture import module,sprite,export,init

def original():
    # 21-byte frame header, same supported topology as the private originals;
    # these are synthetic tag payloads, not Ubisoft assets.
    header=b"\x20\x00\x00\x00\x00\x00\x00\x18\x01\x00"
    # Nbits=8 yields RECT ceil(37/8)=5, so header is 9 bytes;
    # Nbits=16 yields RECT ceil(69/8)=9, plus four frame bytes.
    header=b"\x80"+b"\0"*8+b"\x00\x18\x01\x00"
    body=header+tag(69,b"\0"*4)+tag(249,b"\0"*4)+tag(9,b"\0"*3)+tag(12,b"\0")
    body+=sprite(1)+export(1,b"Other")+init(1,b"\0")+tag(1,b"")+tag(0,b"")
    return b"UEF\x08"+struct.pack("<I",len(body)+8)+body
class PreviewTests(unittest.TestCase):
    def test_append(self):
        raw=original()
        result,report=build_preview(raw,module(),1)
        self.assertEqual(report["new_character_id"],2)
        self.assertEqual(report["insertion_offset"],len(raw)-4)
        self.assertEqual(report["preview_classes"],2)
        self.assertTrue(report["original_tag_bytes_preserved"])
        self.assertEqual(check_host(result,2)[1],{1,2})
        self.assertFalse(report["deployable"])
    def test_reference_match_and_normalized_input(self):
        raw=original();mod=module()
        expected,_=build_preview(raw,mod,1)
        key="aa518b5643125bbf"
        spec={"bytes":len(raw),"sha256":digest(raw),"classes":1,
              "frame_offset":len(raw)-4,"preview_bytes":len(expected),"preview_sha256":digest(expected)}
        normalized=b"FWS"+raw[3:]
        self.assertEqual(original_uef(normalized),raw)
        with patch.dict(ORIGINALS,{key:spec}),patch("feu_class_preview.MODULE_SHA256",digest(mod)):
            result,report=verified_preview(normalized,mod,key)
            self.assertEqual(result,expected)
            self.assertTrue(report["independent_reference_match"])
            spec["preview_sha256"]="0"*64
            with self.assertRaisesRegex(ValueError,"independent private reference"):
                verified_preview(raw,mod,key)
        with self.assertRaises(ValueError):original_uef(b"CWS"+raw[3:])
    def test_pin_and_refusals(self):
        with self.assertRaisesRegex(ValueError,"original UEF identity"):verified_preview(original(),module(),"aa518b5643125bbf")
        with self.assertRaises(ValueError):build_preview(original(),module(),2)
        with self.assertRaises(ValueError):build_preview(original()[:-1],module(),1)
        with self.assertRaises(ValueError):build_preview(original().replace(b"Other\0",b"OtherX"),module(),1)
        preview,_=build_preview(original(),module(),1)
        with self.assertRaisesRegex(ValueError,"controller name already present"):build_preview(preview,module(),2)
if __name__=="__main__":unittest.main()
