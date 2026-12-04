import hashlib
import json
from pathlib import Path
import subprocess
import tempfile
import unittest
from rtx_smoke_session import PINS, PASS, CANCEL, RETIRE, check_log, run_modes, verify_runtime

def good_log():
    return ("\n".join(f"frame={i} output={'1920x1080' if i<8 else '1280x720'} finite_rgb=yes left_R=.25 right_R=1"
                      for i in range(16)) +
            "\n" + "\n".join(f"motion_decode_frame={i} verified_synthetic_readback=yes" for i in range(8,16)) +
            "\n" + "\n".join(f"depth_decode_frame={i} reversed_z=yes verified_synthetic_readback=yes" for i in range(8,16)) +
            "\nintentional boundary rejection: 0x80004005\n" + CANCEL + " sl.Result=0\n" + RETIRE + "\n" + PASS + "\n").encode()

class SmokeSessionTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        root = Path(self.tmp.name)
        self.runtime = root / "runtime"
        self.runtime.mkdir()
        self.exe = root / "fc4_rtx_smoke.exe"
        self.exe.write_bytes(b"exe fixture")
        self.exe.with_name("FC4Streamline.dll").write_bytes(b"dll fixture")
        self.output = root / "results"
        self.pins = {}
        for name in PINS:
            payload = name.encode()
            (self.runtime / name).write_bytes(payload)
            self.pins[name] = hashlib.sha256(payload).hexdigest()

    def test_pins_match_cpp(self):
        cpp = (Path(__file__).resolve().parents[1] / "src" / "streamline_runtime_api.cpp").read_text()
        self.assertEqual(len(PINS), 4)
        for name, digest in PINS.items():
            self.assertIn(name, cpp)
            self.assertIn(digest, cpp)

    def test_all_modes(self):
        seen = []
        def fake(args, **kwargs):
            seen.append(args)
            kwargs["stdout"].write(good_log())
            self.assertFalse(kwargs["shell"])
            self.assertEqual(kwargs["timeout"], 180)
            return subprocess.CompletedProcess(args, 0)
        result = run_modes(self.exe, self.runtime, self.output, run=fake, pins=self.pins)
        self.assertTrue(result["all_passed"])
        self.assertEqual([x[-2:] for x in seen], [["project","0"],["project","1"],["project","2"]])
        self.assertEqual(json.loads((self.output/"summary.json").read_text()), result)
        with self.assertRaises(FileExistsError):
            run_modes(self.exe, self.runtime, self.output, run=fake, pins=self.pins)
        self.assertEqual(len(seen), 3)

    def test_dlaa_only_and_exact_geometry(self):
        seen=[]
        native=b"render=1920x1080 output=1920x1080 moving=no\nrender=1280x720 output=1280x720 moving=yes\n"
        def fake(args, **kw):
            seen.append(args[-2:])
            kw["stdout"].write(native+good_log())
            return subprocess.CompletedProcess(args,0)
        result=run_modes(self.exe,self.runtime,self.output,run=fake,pins=self.pins,modes=("dlaa_k",))
        self.assertTrue(result["all_passed"])
        self.assertEqual(seen,[["project","3"]])
        log=self.output/"dlaa_k.log"
        log.write_bytes(native.replace(b"render=1920x1080",b"render=1280x720")+good_log())
        self.assertFalse(check_log(log,"dlaa_k"))
        log.write_bytes(good_log())
        self.assertFalse(check_log(log,"dlaa_k"))
        log.write_bytes(good_log().replace(RETIRE.encode(),b""))
        self.assertFalse(check_log(log,"quality_k"))
        legacy=good_log().replace(CANCEL.encode(),b"cancel deferred: HRESULT=0x00000000").replace(RETIRE.encode(),b"")
        log.write_bytes(legacy)
        self.assertTrue(check_log(log))
        self.assertFalse(check_log(log,"quality_k"))
        for modes in ((),("invalid",),("dlaa_k","dlaa_k")):
            with self.assertRaises(ValueError):run_modes(self.exe,self.runtime,self.output,run=fake,pins=self.pins,modes=modes)

    def test_reject_changed_runtime(self):
        (self.runtime / "sl.common.dll").write_bytes(b"wrong")
        with self.assertRaises(ValueError):
            verify_runtime(self.runtime, self.pins)
        with self.assertRaises(ValueError):
            run_modes(self.exe, self.runtime, self.output, run=lambda *a, **kw: self.fail(), pins=self.pins)
        self.assertFalse(self.output.exists())

    def test_timeout_stops_sequence(self):
        def fake(args, **kw):
            raise subprocess.TimeoutExpired(args, kw["timeout"])
        result = run_modes(self.exe, self.runtime, self.output, run=fake, pins=self.pins)
        self.assertEqual([r["status"] for r in result["modes"]], ["timeout","skipped_after_fault","skipped_after_fault"])
        self.assertFalse(result["all_passed"])

    def test_zero_without_evidence_fails(self):
        def fake(args, **kw):
            kw["stdout"].write((PASS+"\n").encode())
            return subprocess.CompletedProcess(args, 0)
        result = run_modes(self.exe, self.runtime, self.output, run=fake, pins=self.pins)
        self.assertEqual([r["status"] for r in result["modes"]], ["failed"]*3)
        self.assertFalse(result["all_passed"])

    def test_teardown_failure_stops(self):
        def fake(args, **kw):
            return subprocess.CompletedProcess(args, 17)
        result = run_modes(self.exe, self.runtime, self.output, run=fake, pins=self.pins)
        self.assertEqual([r["status"] for r in result["modes"]], ["device_or_process_fault","skipped_after_fault","skipped_after_fault"])

if __name__ == "__main__":
    unittest.main()
