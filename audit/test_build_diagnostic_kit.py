import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest

class KitTests(unittest.TestCase):
    def test_staged_menu_tool_and_binary_manifest(self):
        script=Path(__file__).with_name("build_diagnostic_kit.py")
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            native=root/"native"
            (native/"Release").mkdir(parents=True)
            (native/"proxy"/"Release").mkdir(parents=True)
            for name in ("FC4Enhanced.dll","FC4D3D11Bridge.dll"):
                (native/"Release"/name).write_bytes(name.encode())
            (native/"proxy"/"Release"/"d3d11.dll").write_bytes(b"fixture")
            license=root/"license.txt";license.write_text("test fixture")
            out=root/"kit"
            subprocess.run([sys.executable,str(script),str(native),str(out),"--minhook-license",str(license)],check=True)
            self.assertTrue((out/"feu_menu_sources.py").is_file())
            subprocess.run([sys.executable,str(out/"feu_menu_sources.py"),"--help"],check=True,capture_output=True)
            manifest=json.loads((out/"manifest.json").read_text())
            self.assertTrue(manifest["diagnostic_only"])
            self.assertEqual(set(manifest["files"]),{"FC4Enhanced.dll","FC4D3D11Bridge.dll","d3d11.dll"})
if __name__=="__main__":unittest.main()
