"""Apply only existing native XML settings, with an explicit reversible receipt."""
import argparse
import hashlib
import json
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

from stage import defaults,parse,transform_profile
sys.path.insert(0,str(Path(__file__).resolve().parent.parent/"audit"))
from full_validation import check_profile,replace_profile
from diagnostic_session import exclusive_write,require_closed

FIELDS={"quality_preset","lighting_quality","alpha_to_coverage","texture","mip0","fov_mode","fov_scale_pct"}
def sha(raw):return hashlib.sha256(raw).hexdigest()
def bounded(path,limit=2_000_000):
    with path.open("rb") as f:raw=f.read(limit+1)
    if len(raw)>limit:raise ValueError("file too large")
    return raw

def prepare(settings,raw):
    # Refuse to claim pending runtime, ADS, archive or overlay settings apply.
    unsupported=[k for k,v in settings.items() if k not in FIELDS and v!=defaults()[k]]
    if unsupported:raise ValueError("not applicable by native profile backend: "+", ".join(unsupported))
    root=ET.fromstring(raw) if b'<!' not in raw and b'\x00' not in raw and len(raw)<=2_000_000 else None
    if root is None:raise ValueError("unsupported XML")
    r=root.find("RenderProfile");q=root.find("RenderProfile/CustomQuality/quality")
    if r is None or q is None:raise ValueError("unsupported XML structure")
    if settings["texture"]!="preserve" and "TextureQuality" not in q.attrib:raise ValueError("TextureQuality missing")
    if settings["mip0"]!="preserve" and "DisableLoadingMip0" not in r.attrib:raise ValueError("DisableLoadingMip0 missing")
    transformed,report=transform_profile(settings,raw)
    report["native_profile_fields_only"]=True
    return transformed,report

def apply(profile,settings,receipt,ask=input):
    require_closed()
    profile=check_profile(profile)
    raw=bounded(profile);new,report=prepare(settings,raw)
    if new==raw:return None
    print(json.dumps({"profile":str(profile),"requested":{k:settings[k] for k in FIELDS if settings[k]!=defaults()[k]},"engine_application_verified":False},indent=2))
    if ask("Apply profile fields and create original backup? [y/N] ").strip().lower()!="y":return None
    if bounded(profile)!=raw:raise ValueError("profile changed before apply")
    receipt.mkdir(parents=True,exist_ok=False)
    exclusive_write(receipt/"original.GamerProfile.xml",raw)
    exclusive_write(receipt/"receipt.json",json.dumps({"schema":1,"profile":str(profile),"original_sha256":sha(raw),"applied_sha256":sha(new)},indent=2).encode())
    try:
        replace_profile(profile,new)
        if sha(bounded(profile))!=sha(new):raise ValueError("profile write mismatch")
    except BaseException:
        print("Backup retained:",receipt,file=sys.stderr)
        raise
    return report

def restore(profile,receipt,ask=input):
    require_closed()
    profile=check_profile(profile)
    meta=json.loads(bounded(receipt/"receipt.json",16384))
    if meta.get("schema")!=1 or Path(meta["profile"]).resolve()!=profile:raise ValueError("receipt/profile mismatch")
    old=bounded(receipt/"original.GamerProfile.xml")
    if sha(old)!=meta["original_sha256"]:raise ValueError("backup hash mismatch")
    now=bounded(profile)
    if sha(now)==meta["original_sha256"]:return False
    if sha(now)!=meta["applied_sha256"]:raise ValueError("profile changed since apply; refusing to overwrite newer settings. Original backup retained.")
    if ask("Restore original profile bytes? [y/N] ").strip().lower()!="y":return False
    if bounded(profile)!=now:raise ValueError("profile changed before restore")
    replace_profile(profile,old)
    if bounded(profile)!=old:raise ValueError("restore verification failed")
    return True

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--profile",required=True,type=Path);p.add_argument("--receipt",required=True,type=Path)
    mode=p.add_mutually_exclusive_group(required=True);mode.add_argument("--settings",type=Path);mode.add_argument("--restore",action="store_true")
    a=p.parse_args()
    if sys.platform!="win32":p.error("Windows only")
    try:
        if a.restore:print("Restored:",restore(a.profile,a.receipt))
        else:
            report=apply(a.profile,parse(bounded(a.settings,16384).decode("utf-8")),a.receipt)
            if report is not None:print("Native profile updated. Restart required; game effect not verified. Backup:",a.receipt)
    except (OSError,ValueError,KeyError,ET.ParseError) as e:p.error(str(e))
if __name__=="__main__":main()
