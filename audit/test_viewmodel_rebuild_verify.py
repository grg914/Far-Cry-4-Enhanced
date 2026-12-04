"""Regression for decoded manifest digests vs stored FAT payloads."""
import hashlib,io,struct,unittest
from viewmodel_rebuild_verify import verify_non_fov,verify_fov_payload,vehicle,rebuild

class NonFovDigestTests(unittest.TestCase):
    def setUp(self):
        self.key='0000000100000002'
        self.decoded=b'abcd'
        self.stored=bytes([21])+self.decoded+bytes([17,0,0])
        self.flags=(len(self.decoded)<<2)|1
        self.digest=hashlib.sha256(self.decoded).hexdigest()
        self.record=(self.flags,3,len(self.stored))
    def source(self,raw=None):
        return io.BytesIO(b'pad'+(self.stored if raw is None else raw)+b'other')
    def test_compressed_manifest_uses_decoded_digest(self):
        self.assertNotEqual(hashlib.sha256(self.stored).hexdigest(),self.digest)
        self.assertEqual(verify_non_fov(self.key,self.stored,self.flags,self.source(),self.record,self.digest),1)
    def test_raw_manifest(self):
        self.assertEqual(verify_non_fov(self.key,self.decoded,0,self.source(self.decoded),(0,3,4),self.digest),0)
    def test_metadata_mismatch(self):
        with self.assertRaisesRegex(ValueError,'record metadata mismatch'):
            verify_non_fov(self.key,self.stored,0,self.source(),self.record,self.digest)
    def test_stored_mismatch(self):
        with self.assertRaisesRegex(ValueError,'stored payload mismatch'):
            verify_non_fov(self.key,self.stored,self.flags,self.source(b'x'*len(self.stored)),self.record,self.digest)
    def test_manifest_mismatch(self):
        with self.assertRaisesRegex(ValueError,'decoded manifest digest mismatch'):
            verify_non_fov(self.key,self.stored,self.flags,self.source(),self.record,hashlib.sha256(self.stored).hexdigest())
    def test_invalid_compressed_stream(self):
        invalid=self.stored[:-1]
        with self.assertRaises(ValueError):
            verify_non_fov(self.key,invalid,self.flags,self.source(invalid),(self.flags,3,len(invalid)),self.digest)

class FovPayloadVerificationTests(unittest.TestCase):
    def setUp(self):
        self.pairs=vehicle['PAIRS'];self.desired=dict.fromkeys(self.pairs,120)
        self.raw=b'nbCF\x02\x00\x00\x00'+struct.pack('<II',0,3)
        self.raw+=b'\x00'+struct.pack('<I',self.pairs[0][0])+b'\x03'
        for field,val in ((self.pairs[0][1],85),(self.pairs[1][1],115),(123,42)):
            self.raw+=struct.pack('<IBf',field,4,val)
        self.edited=rebuild.view.edit_fields(self.raw,self.desired)
    def test_valid(self):
        verify_fov_payload('fixture',self.edited,self.raw,self.desired)
    def test_non_fov_edit_rejected(self):
        foreign=bytearray(self.edited);struct.pack_into('<f',foreign,len(foreign)-4,43)
        with self.assertRaisesRegex(ValueError,'Unrelated FCB bytes'):
            verify_fov_payload('fixture',bytes(foreign),self.raw,self.desired)
    def test_wrong_value_rejected(self):
        with self.assertRaisesRegex(ValueError,'output value mismatch'):
            verify_fov_payload('fixture',self.raw,self.raw,self.desired)
    def test_structure_rejected(self):
        with self.assertRaises(ValueError):
            verify_fov_payload('fixture',self.edited+b'x',self.raw,self.desired)

if __name__=='__main__':unittest.main()
