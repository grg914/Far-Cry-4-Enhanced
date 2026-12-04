"""Regression for decoded manifest digests vs stored FAT payloads."""
import hashlib,io,unittest
from viewmodel_rebuild_verify import verify_non_fov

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

if __name__=='__main__':unittest.main()
