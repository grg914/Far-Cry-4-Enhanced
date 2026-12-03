import hashlib
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
from stage_private_runtime import BASE,REFLEX,PINS,stage

class PrivatePayloadTests(unittest.TestCase):
    def test_runtime_pins_agree(self):
        root=Path(__file__).resolve().parents[1]
        inventory=json.loads((root/"audit/nvidia-private-runtime-2026-12-03.json").read_text())
        source=(root/"src/streamline_runtime_api.cpp").read_text()
        for name in BASE+REFLEX:
            f=next(x for x in inventory["files"] if x["name"]==name)
            self.assertEqual(PINS[name],{"bytes":f["bytes"],"sha256":f["sha256"]})
            self.assertIn(f["sha256"],source)
            self.assertIn(name,source)
        self.assertEqual(set(PINS),set(BASE+REFLEX))
    def test_stage_exact_selection_and_refuse_changes(self):
        with tempfile.TemporaryDirectory() as t:
            root=Path(t);src=root/"source";src.mkdir()
            data={name:("synthetic "+name).encode() for name in BASE+REFLEX}
            pins={name:{"bytes":len(b),"sha256":hashlib.sha256(b).hexdigest()} for name,b in data.items()}
            for name,b in data.items():(src/name).write_bytes(b)
            (src/"sl.dlss_nr.dll").write_bytes(b"excluded")
            (src/"nvngx_dlssnr.dll").write_bytes(b"excluded")
            with patch("stage_private_runtime.PINS",pins):
                out=root/"base";report=stage(src,out)
                self.assertEqual(set(p.name for p in out.iterdir()),set(BASE)|{"private-payload-report.json"})
                self.assertFalse(report["deployable"])
                self.assertFalse(report["authenticode_verified"])
                self.assertEqual((out/BASE[0]).read_bytes(),data[BASE[0]])
                self.assertEqual(set(stage(src,root/"full",True)["files"]),set(BASE+REFLEX))
                with self.assertRaisesRegex(ValueError,"output already exists"):stage(src,out)
                with self.assertRaisesRegex(ValueError,"separate"):stage(src,src/"nested")
                (src/BASE[0]).write_bytes(b"x"*len(data[BASE[0]]))
                with self.assertRaisesRegex(ValueError,"SHA256 mismatch"):stage(src,root/"bad")
                self.assertFalse((root/"bad").exists())
                (src/BASE[0]).write_bytes(data[BASE[0]])
                (src/BASE[1]).unlink()
                with self.assertRaisesRegex(ValueError,"missing selected"):stage(src,root/"missing")
                self.assertFalse((root/"missing").exists())
                # A hardlink to an otherwise byte-identical file is refused.
                os.link(src/BASE[0],src/BASE[1])
                with self.assertRaisesRegex(ValueError,"nonlinked"):stage(src,root/"linked")
                self.assertFalse((root/"linked").exists())
if __name__=="__main__":unittest.main()
