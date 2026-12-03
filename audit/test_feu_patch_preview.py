import hashlib
import json
from pathlib import Path
import struct
import sys
import tempfile
import unittest

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/"menu"))
import feu_patch_preview as p

def fixture():
    data=b"oldAoldBother!"
    keys=("aa518b5643125bbf","fa01acc3ada3e8ea","1111111111111111")
    fat=struct.pack("<6I",0x46415432,9,0,0,0,3)
    for key,x,off,length in zip(keys,(101,201,0),(0,4,8),(4,4,6)):
        fat+=struct.pack("<5I",int(key[:8],16),int(key[8:],16),x,off>>2,((off&3)<<30)|length)
    fat+=bytes(8)
    previews={keys[0]:b"UEF\x08syntheticA",keys[1]:b"UEF\x08syntheticB!"}
    specs={k:{"bytes":n,"preview_bytes":len(previews[k]),"preview_sha256":p.sha(previews[k])}
           for k,n in zip(keys[:2],(25,50))}
    return data,fat,previews,specs,{"fat":p.sha(fat),"dat":p.sha(data)}

class ArchivePreviewTests(unittest.TestCase):
    def test_source_pins(self):
        a=json.loads((ROOT/"audit/dunia-original-source-audit.json").read_text())
        b=json.loads((ROOT/"audit/feu-original-menu-evidence.json").read_text())
        for ext in ("fat","dat"):self.assertEqual(p.SOURCE_PINS[ext],a["files_sha256"]["patch."+ext])
        self.assertEqual(p.SOURCE_COUNT,a["fat_decoded"]["patch"])
        self.assertEqual(p.SOURCE_DAT_BYTES,b["archives"]["patch"]["dat_bytes"])
    def test_append_preserves_all_original_dat_and_other_rows(self):
        data,fat,previews,specs,pins=fixture()
        with tempfile.TemporaryDirectory() as t:
            root=Path(t);source=root/"source";source.mkdir()
            (source/"patch.fat").write_bytes(fat);(source/"patch.dat").write_bytes(data)
            out=root/"out"
            kwargs=dict(pins=pins,specs=specs,count=3,dat_size=len(data))
            r=p.build_pair(source,out,previews,**kwargs)
            new=(out/"patch.fat").read_bytes();blob=(out/"patch.dat").read_bytes()
            self.assertEqual(blob[:len(data)],data)
            self.assertEqual(new[:32],fat[:32]) # header and first key
            self.assertEqual(new[64:],fat[64:]) # unrelated record and trailer
            self.assertEqual((source/"patch.dat").read_bytes(),data)
            self.assertEqual((source/"patch.fat").read_bytes(),fat)
            for row in r["appended"]:
                self.assertEqual(row["offset"]%16,0)
                self.assertEqual(blob[row["offset"]:row["offset"]+row["bytes"]],previews[row["key"]])
            self.assertEqual(r["output_sha256"],{"fat":p.sha(new),"dat":p.sha(blob)})
            self.assertFalse(r["deployable"])
            with self.assertRaisesRegex(ValueError,"already exists"):p.build_pair(source,out,previews,**kwargs)
            self.assertEqual((out/"patch.dat").read_bytes(),blob)
            with self.assertRaisesRegex(ValueError,"separate"):p.build_pair(source,source/"nested",previews,**kwargs)
            (source/"patch.dat").write_bytes(b"x"*len(data))
            with self.assertRaisesRegex(ValueError,"DAT identity"):p.build_pair(source,root/"bad",previews,**kwargs)
            self.assertFalse((root/"bad").exists())
    def test_reject_wrong_preview_and_malformed_index(self):
        data,fat,previews,specs,pins=fixture()
        bad=dict(previews);bad[next(iter(bad))]=b"UEF\x08wrong"
        with self.assertRaisesRegex(ValueError,"preview identity"):p.plan_index(fat,len(data),bad,specs,3)
        with self.assertRaisesRegex(ValueError,"exact preview set"):p.plan_index(fat,len(data),{},specs,3)
        duplicate=fat[:44]+fat[24:32]+fat[52:]
        with self.assertRaisesRegex(ValueError,"invalid FAT record"):p.plan_index(duplicate,len(data),previews,specs,3)
        with self.assertRaisesRegex(ValueError,"invalid FAT record"):p.plan_index(fat,len(data)-1,previews,specs,3)
    def test_verify_prefix_and_appended_data(self):
        data,fat,previews,specs,pins=fixture()
        new,appends,size=p.plan_index(fat,len(data),previews,specs,3)
        blob=bytearray(data)
        for key,off,b in appends:blob.extend(bytes(off-len(blob)));blob.extend(b)
        with tempfile.TemporaryDirectory() as t:
            dest=Path(t)/"patch.dat"
            dest.write_bytes(blob)
            self.assertEqual(p.verify_dat(dest,len(data),pins["dat"],appends,size),p.sha(blob))
            for index,reason in ((0,"prefix changed"),(len(data),"padding"),(size-1,"FEU mismatch")):
                corrupt=bytearray(blob);corrupt[index]^=1;dest.write_bytes(corrupt)
                with self.assertRaisesRegex(ValueError,reason):p.verify_dat(dest,len(data),pins["dat"],appends,size)

if __name__=="__main__":unittest.main()
