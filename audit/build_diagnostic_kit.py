"""Stage only project-built binaries and diagnostic scripts after successful CI."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
from analyze_runtime_report import candidate_roles_from_audit

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("native",type=Path)
    p.add_argument("output",type=Path)
    p.add_argument("--minhook-license",type=Path,required=True)
    a=p.parse_args()
    a.output.mkdir(parents=True,exist_ok=False)
    source={"FC4Enhanced.dll":a.native/"Release"/"FC4Enhanced.dll",
            "FC4D3D11Bridge.dll":a.native/"Release"/"FC4D3D11Bridge.dll",
            "d3d11.dll":a.native/"proxy"/"Release"/"d3d11.dll"}
    hashes={}
    for name,path in source.items():
        target=a.output/name
        shutil.copyfile(path,target)
        hashes[name]=hashlib.sha256(target.read_bytes()).hexdigest()
    root=Path(__file__).resolve().parent
    for name in ("diagnostic_session.py","game_preflight.py","analyze_runtime_report.py","temporal-constants.json","subresolution_experiment.py","analyze_camera_samples.py","full_validation.py","native_source_inventory.py","feu_menu_sources.py","native_ui_receiver.py"):
        shutil.copyfile(root/name,a.output/name)
    roles=candidate_roles_from_audit(json.loads((root/"native-pipeline-evidence.json").read_text(encoding="utf-8")))
    (a.output/"candidate-roles.json").write_text(json.dumps(roles,indent=2,sort_keys=True),encoding="utf-8")
    shutil.copyfile(root.parent/"docs"/"diagnostic-session-v0.54.md",a.output/"README.md")
    shutil.copyfile(root.parent/'settings'/'Enhanced.cfg',a.output/'Enhanced.cfg')
    shutil.copyfile(a.minhook_license,a.output/"MinHook-LICENSE.txt")
    (a.output/"manifest.json").write_text(json.dumps({"schema":1,"diagnostic_only":True,"files":hashes},indent=2),encoding="utf-8")
if __name__=="__main__":
    main()
