import hashlib,tempfile,unittest
from pathlib import Path
from unittest.mock import patch
import rebuild

class GoldenSelectionTests(unittest.TestCase):
    def test_shared_conflict_domain_and_single_verification(self):
        def pkg(name,offset,data,digest):
            return dict(name=name,eligible=True,offset=offset,size=len(data),
                        sha256=hashlib.sha256(data).hexdigest(),
                        files=[dict(path="graphics/example.bin",sha256=digest)])
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp);src=root/"golden.bin";src.write_bytes(b"ab")
            out=root/"out";out.mkdir()
            packages=[pkg("one.a3",0,b"a","one"),pkg("two.a3",1,b"b","two")]
            with patch.object(rebuild.b,"G",{"packages":packages}),patch.object(rebuild.b,"require") as verify:
                with self.assertRaisesRegex(ValueError,"direct path conflict"):
                    rebuild.selected_golden(src,["one.a3","two.a3"],out)
                self.assertEqual(list(out.iterdir()),[])
                verify.assert_called_once()
                verify.reset_mock()
                packages[1]["files"][0]["sha256"]="one"
                self.assertEqual(rebuild.selected_golden(src,["one.a3","two.a3"],out),2)
                verify.assert_called_once()
                self.assertEqual((out/"one.a3").read_bytes(),b"a")
                self.assertEqual((out/"two.a3").read_bytes(),b"b")
                with self.assertRaisesRegex(ValueError,"duplicate package"):
                    rebuild.selected_golden(src,["one.a3","one.a3"],out)
                with self.assertRaises(FileExistsError):
                    rebuild.selected_golden(src,["one.a3"],out)
if __name__=="__main__":unittest.main()
