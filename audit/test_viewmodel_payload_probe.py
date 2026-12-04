import io,struct,unittest,hashlib
from viewmodel_payload_probe import view,read_index,read_record,source_evidence

class ViewmodelPayloadTests(unittest.TestCase):
    def test_lzo_literal_and_match(self):
        raw=bytes([21])+b'abcd'+bytes([17,0,0])
        self.assertEqual(view.lzo1x_decode(raw,4),b'abcd')
        match=bytes([21])+b'abcd'+bytes([64,0,17,0,0])
        self.assertEqual(view.lzo1x_decode(match,7),b'abcdddd')
        for invalid in (raw[:-1],raw+b'x',bytes([64,0,17,0,0])):
            with self.assertRaises(ValueError):view.lzo1x_decode(invalid,4)
        with self.assertRaises(ValueError):view.lzo1x_decode(raw,3)
        self.assertEqual(read_record(io.BytesIO(raw),[17,0,len(raw)]),(raw,b'abcd'))
    def test_pinned_records(self):
        e=source_evidence()
        self.assertEqual(len(e['records']),46)
        self.assertEqual(sum(x[2] for x in e['records'].values()),306814)
        self.assertEqual(sum(x[0]>>2 for x in e['records'].values()),546940)
    def test_index_exact_match(self):
        raw=struct.pack('<6I',0x46415432,9,769,0,0,1)+struct.pack('<5I',1,2,17,0,7)+bytes(8)
        e={'sha256':hashlib.sha256(raw).hexdigest(),'platform':769,'entries':1,'records':{'0000000100000002':[17,0,7]}}
        self.assertEqual(read_index(raw,e),e['records'])
        with self.assertRaises(ValueError):read_index(raw+b'x',e)
        e['records']['0000000100000002'][1]=1
        with self.assertRaises(ValueError):read_index(raw,e)
if __name__=='__main__':unittest.main()
