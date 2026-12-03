import struct
import unittest
from camera_shader_audit import inventory, reflection, portable_lzo1x

def fixture(version=0xfffe0500, cls=2, used=2, variable=b"ProjectionMatrix", size=64):
    # Minimal synthetic RDEF table; no original shader bytecode or offsets.
    r=bytearray(256)
    struct.pack_into("<5I",r,0,1,32,1,56,version)
    struct.pack_into("<6I",r,32,160,1,88,96,0,0)
    struct.pack_into("<8I",r,56,160,0,0,0,0,3,1,0)
    struct.pack_into("<5I",r,88,200,16,size,used,128)
    struct.pack_into("<6H",r,128,cls,3,4,4,0,0)
    provider=b"CViewportShaderParameterProvider\0"
    r[160:160+len(provider)]=provider
    r[200:200+len(variable)+1]=variable+b"\0"
    # Minimal SHDR tag identifies stage, no executable payload.
    shdr=b"SHDR"+struct.pack("<2I",4,(1<<16)|0x50)
    rdef=b"RDEF"+struct.pack("<I",len(r))+r
    header=bytearray(40);header[:4]=b"DXBC"
    struct.pack_into("<4I",header,24,40+len(shdr)+len(rdef),2,40,40+len(shdr))
    return bytes(header+shdr+rdef)

class CameraAuditTests(unittest.TestCase):
    def test_matrix_layout_and_metadata_only(self):
        a=inventory([("fixture",fixture())])
        self.assertEqual(len(a["candidate_buffers"]),1)
        row=a["candidate_buffers"][0];self.assertEqual(row["stage"],"vertex")
        self.assertEqual(row["slot"],3);self.assertTrue(row["reference_provider"])
        self.assertEqual(row["matrices"],[dict(name="ProjectionMatrix",offset=16,size=64,storage="rows",used=True,reference_name=True)])
        self.assertFalse(a["activation_allowed"])
        self.assertFalse(a["camera_semantics_verified"])
    def test_columns_unused_and_other_name(self):
        a=inventory([("fixture",fixture(cls=3,used=0,variable=b"CustomViewMatrix"))])
        m=a["candidate_buffers"][0]["matrices"][0]
        self.assertEqual(m["storage"],"columns")
        self.assertFalse(m["used"]);self.assertFalse(m["reference_name"])
    def test_fc4_underscore_name(self):
        m=inventory([('fixture',fixture(variable=b'_ProjectionMatrix',used=0))])['candidate_buffers'][0]['matrices'][0]
        self.assertTrue(m['reference_name']);self.assertFalse(m['used'])
    def test_reject_wrong_types(self):
        for raw in (fixture(cls=1),fixture(size=48),fixture(version=0xfffe0400)):
            self.assertEqual(inventory([("fixture",raw)])["candidate_buffers"],[])
    def test_bad_table(self):
        with self.assertRaises(ValueError):reflection(b"\0"*4,[])
    def test_portable_lzo(self):
        # 4 literals followed by length-3 overlapping M2 backreference.
        raw=bytes([21])+b"abcd"+bytes([64,0,17,0,0])
        self.assertEqual(portable_lzo1x(raw,7),b"abcdddd")
        for damaged,size in ((raw[:-1],7),(raw+b"x",7),(raw,6),(raw,8)):
            with self.assertRaises(ValueError):portable_lzo1x(damaged,size)
    def test_publication_reverse_lookup(self):
        import hashlib
        from unittest.mock import patch
        from camera_shader_audit import publication_migoto_map, migoto_hash
        raw=b"prefixab";sha=hashlib.sha256(b"ab").hexdigest()
        row=dict(sha256=sha,stage="pixel",file_offset="0x6",size=2)
        with patch("camera_shader_audit.inspector.inspect",return_value=[row]):
            result=publication_migoto_map([("a",raw),("b",raw)],{sha:"producer","missing":"final_blit"})
        self.assertEqual(result["matches"][0]["fnv64"],migoto_hash(b"ab"))
        self.assertEqual(result["matches"][0]["resource_count"],2)
        self.assertEqual(result["unmatched"],["missing"])
        self.assertFalse(result["activation_allowed"])
        self.assertFalse(result["global_collision_check_performed"])
    def test_publication_disassembly_exact_identity(self):
        import hashlib
        from unittest.mock import patch,Mock
        from camera_shader_audit import publication_disassembly,migoto_hash
        raw=b"prefixab";sha=hashlib.sha256(b"ab").hexdigest()
        row=dict(sha256=sha,stage="pixel",file_offset="0x6",size=2,bindings=[])
        keys={"a":("producer",sha,migoto_hash(b"ab"))}
        dis=Mock(return_value="synthetic assembly")
        with patch("camera_shader_audit.inspector.inspect",return_value=[row]):
            result=publication_disassembly([("ignored",raw),("a",raw)],dis,keys)
            dis.assert_called_once_with(b"ab")
            self.assertFalse(result["activation_allowed"])
            self.assertEqual(result["matches"][0]["assembly"],"synthetic assembly")
            with self.assertRaises(ValueError):publication_disassembly([("a",b"prefixac")],dis,keys)
            with self.assertRaises(ValueError):publication_disassembly([],dis,keys)
    def test_native_msaa_disassembly(self):
        import hashlib
        from unittest.mock import patch,Mock
        from camera_shader_audit import native_msaa_disassembly,migoto_hash
        raw=b"prefixab";sha=hashlib.sha256(b"ab").hexdigest()
        row=dict(sha256=sha,stage="pixel",file_offset="0x6",size=2,bindings=[])
        dis=Mock(return_value="synthetic assembly")
        with patch("camera_shader_audit.inspector.inspect",return_value=[row]):
            result=native_msaa_disassembly([("a",raw),("b",raw)],dis,target=sha,expected_size=2)
            dis.assert_called_once_with(b"ab")
            self.assertEqual(result["matching_occurrences"],2)
            self.assertEqual(result["matches"][0]["fnv64"],migoto_hash(b"ab"))
            self.assertFalse(result["activation_allowed"])
            for invalid in (b"prefixac",b"prefixa"):
                with self.assertRaises(ValueError):native_msaa_disassembly([("a",invalid)],dis,target=sha,expected_size=2)
            with self.assertRaises(ValueError):native_msaa_disassembly([],dis,target=sha,expected_size=2)
    def test_duplicate(self):
        self.assertEqual(len(inventory([("fixture",fixture()),("fixture",fixture())])["candidate_buffers"]),1)

if __name__=="__main__":
    unittest.main()
