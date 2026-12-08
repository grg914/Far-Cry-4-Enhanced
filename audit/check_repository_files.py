"""Check committed tree only; no working-tree traversal or file contents.
A 5 MB decimal limit applies to every tracked blob, including docs.
This CI check detects a bad commit after push; it cannot prevent upload.
"""
import fnmatch
import subprocess
import sys

LIMIT=5_000_000


def violations(tree):
    bad=[]
    for record in tree.split(b"\0"):
        if not record:
            continue
        metadata,path=record.split(b"\t",1)
        mode,kind,oid,size=metadata.split()
        if kind!=b"blob":
            continue
        name=path.decode("utf-8","surrogateescape")
        if int(size)>LIMIT or fnmatch.fnmatchcase(name.rsplit("/",1)[-1].lower(),"fc4-corpus*.json"):
            bad.append((name,int(size)))
    return bad


def main():
    tree=subprocess.check_output(["git","ls-tree","-r","-l","-z","HEAD"])
    bad=violations(tree)
    for name,size in bad:
        print(f"Forbidden tracked blob: {name!r} ({size} bytes)",file=sys.stderr)
    return int(bool(bad))


if __name__=="__main__":
    sys.exit(main())
