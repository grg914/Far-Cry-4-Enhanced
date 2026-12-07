import hashlib
import struct
import unittest
from tree_stage_audit import audit, signatures, compatible

# Original synthetic metadata records, not game bytecode.
def chunk(tag, rows):
    prefix = 4 if tag in (b"ISG1", b"OSG1", b"PSG1", b"OSG5") else 0
    stride = 32 if tag.endswith(b"1") else 24+prefix
    table = bytearray(8+stride*len(rows))
    struct.pack_into("<2I",table,0,len(rows),8)
    for i,(semantic,idx,reg,typ,sys,mask) in enumerate(rows):
        pos = 8+i*stride
        no = len(table)
        table.extend(semantic.encode("ascii")+b"\0")
        struct.pack_into("<6I",table,pos+prefix,no,idx,sys,typ,reg,mask)
    return tag+struct.pack("<I",len(table))+table

def shader(stage, inputs=(), outputs=(), patch=(), extended=False):
    chunks = [b"SHDR"+struct.pack("<2I",4,(stage<<16)|0x50)]
    for tag, rows in ((b"ISG1" if extended else b"ISGN",inputs),
                      (b"OSG1" if extended else b"OSGN",outputs),
                      (b"PSG1" if extended else b"PCSG",patch)):
        if rows:
            chunks.append(chunk(tag,rows))
    header=bytearray(32+4*len(chunks));header[:4]=b"DXBC"
    struct.pack_into("<2I",header,24,len(header)+sum(map(len,chunks)),len(chunks))
    off=len(header)
    for i,c in enumerate(chunks):
        struct.pack_into("<I",header,32+4*i,off);off+=len(c)
    return bytes(header)+b"".join(chunks)

world=("world",0,0,3,0,7)
clip=("sv_position",0,0,3,1,15)
edge=("sv_tessfactor",0,0,3,11,7)

class TreeStageAuditTest(unittest.TestCase):
    def test_direct_and_tessellated_candidates(self):
        vs=shader(1,outputs=(world,))
        gs=shader(2,inputs=(world,),outputs=(clip,))
        hs=shader(3,inputs=(world,),outputs=(world,),patch=(edge,),extended=True)
        ds=shader(4,inputs=(world,),outputs=(clip,),patch=(edge,),extended=True)
        wrong=shader(2,inputs=(("wrong",0,0,3,0,7),),outputs=(clip,))
        target=hashlib.sha256(vs).hexdigest()
        report=audit([(str(i),s) for i,s in enumerate([vs,gs,hs,ds,wrong,gs])],{target})
        self.assertFalse(report["activation_allowed"])
        self.assertFalse(report["runtime_binding_verified"])
        self.assertEqual(report["stage_counts"]["geometry"],2)
        self.assertEqual(sorted(tuple(x["stage"] for x in chain) for chain in report["matches"][0]["candidate_chains"]),
                         [("geometry",),("hull","domain")])
        self.assertEqual(report["unmatched_vertices"],[])
    def test_masks_and_extended_names(self):
        p=("_packed_instanceDataIndex_isLeaf",0,1,1,0,4)
        s=signatures(shader(1,outputs=(p,),extended=True))
        self.assertEqual(s["output"][0][0],p[0].lower())
        self.assertTrue(compatible(s["output"],(s["output"][0],)))
        self.assertFalse(compatible(s["output"],((p[0].lower(),0,1,1,0,12),)))
        self.assertFalse(compatible(s["output"],((p[0].lower(),0,2,1,0,4),)))
        self.assertFalse(compatible(s["output"],None))
    def test_invalid_and_missing(self):
        with self.assertRaises(ValueError):
            signatures(shader(1,outputs=(world,world)))
        with self.assertRaises(ValueError):
            signatures(b"DXBC")
        self.assertEqual(audit([],{"a"*64})["unmatched_vertices"],["a"*64])

if __name__=="__main__":
    unittest.main()
