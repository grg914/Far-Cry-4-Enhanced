import json
import tempfile
import unittest
from pathlib import Path
from analyze_runtime_report import analyze_position_dependencies

class PositionDependencyTests(unittest.TestCase):
    def test_identity_and_bounds(self):
        with tempfile.TemporaryDirectory() as t:
            p=Path(t)/"report.active.json"
            camera={"samples":[{"sha256":"a"*64,"command_ordinal":10,"layout_kind":1}]}
            e={"sha256":"a"*64,"command_ordinal":10,"available":True,"cb0_rows":[44,45,46,47,52]}
            def write():p.write_text(json.dumps({"camera_stats":{"position_dependencies":[e]}}))
            write()
            result=analyze_position_dependencies(p,camera)
            self.assertEqual(result["samples"][0]["matrix_dependency_candidates"],{"_ViewRotProjectionMatrix":[44,45,46,47]})
            self.assertFalse(result["samples"][0]["jitter_verified"])
            self.assertFalse(result["activation_allowed"])
            for k,bad in (("sha256","b"*64),("command_ordinal",11),("available",False),("cb0_rows",[44,44]),("cb0_rows",[58])):
                old=e[k];e[k]=bad;write()
                with self.assertRaises(ValueError):analyze_position_dependencies(p,camera)
                e[k]=old
            e["available"]=False;e["cb0_rows"]=[];write()
            self.assertFalse(analyze_position_dependencies(p,camera)["samples"][0]["available"])
            e["failure"]=8;write()
            self.assertEqual(analyze_position_dependencies(p,camera)["samples"][0]["failure"],8)
            for invalid in (0,12,True,"opcode"):
                e["failure"]=invalid;write()
                with self.assertRaises(ValueError):analyze_position_dependencies(p,camera)
            e.update(available=True,cb0_rows=[44],failure=0);write()
            self.assertEqual(analyze_position_dependencies(p,camera)["samples"][0]["failure"],0)
            e.update(reflected_major=5,reflected_minor=0,header_class=1);write()
            self.assertEqual(analyze_position_dependencies(p,camera)["samples"][0]["header_class"],1)
            e["header_class"]=5;write()
            with self.assertRaises(ValueError):analyze_position_dependencies(p,camera)
            p.write_text("{}");self.assertIsNone(analyze_position_dependencies(p,camera))
if __name__=="__main__":unittest.main()
