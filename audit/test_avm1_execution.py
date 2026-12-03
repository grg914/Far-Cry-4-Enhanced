import unittest
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/"menu"))
from execute_avm1_fixture import markers,EXPECTED
class TraceTests(unittest.TestCase):
    def test_markers(self):
        text="\n".join("2026-01-01T00:00:00Z INFO avm_trace: "+m for m in EXPECTED)
        self.assertEqual(markers(text),EXPECTED)
        self.assertEqual(markers("INFO other: FC4_AVM1_PASS\nnot a trace FC4_AVM1_PASS"),[])
        self.assertNotEqual(markers(text+"\nINFO avm_trace: FC4_AVM1_PASS"),EXPECTED)
        self.assertEqual(markers("INFO avm_trace: FC4_AVM1_FAIL:stage"),["FC4_AVM1_FAIL:stage"])
if __name__=="__main__":unittest.main()
