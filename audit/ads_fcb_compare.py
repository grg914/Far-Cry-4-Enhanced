"""Compare matched, locally decoded FC4 weapon archetypes, without editing them.

Four-byte changes are untyped candidate values; no ADS semantics inferred.
Only structurally identical object/field layouts are accepted. Reports contain
hashes and scalar candidates, not game payloads, names or source paths.
"""
import argparse
import hashlib
import json
import math
import pathlib
import runpy
import struct
from collections import Counter

ROOT = pathlib.Path(__file__).resolve().parent.parent
layout = runpy.run_path(str(ROOT / 'native-builder/viewmodel.py'))['fcb_layout']
LIMIT = 16 * 1024 * 1024


def digest(data):
    return hashlib.sha256(data).hexdigest()


def read(path):
    with path.open('rb') as stream:
        data = stream.read(LIMIT + 1)
    if len(data) > LIMIT:
        raise ValueError('FCB size limit')
    return data


def compare(stock, modified):
    sn, sf, sl = layout(stock)
    mn, mf, ml = layout(modified)
    if sn != mn or sl != ml or [(i,a,b,n,r) for i,a,b,_,n,r in sf] != [(i,a,b,n,r) for i,a,b,_,n,r in mf]:
        raise ValueError('FCB logical structure differs; semantic comparison required')
    shared_s = Counter((start, size) for _,_,_,start,size,_ in sf)
    shared_m = Counter((start, size) for _,_,_,start,size,_ in mf)
    linked = {dest for _,dest in sl}
    candidates = []
    changed = 0
    for left, right in zip(sf, mf):
        i,a,b,s,n,ref = left
        t = right[3]
        before, after = stock[s:s+n], modified[t:t+n]
        if before == after:
            continue
        changed += 1
        parent = i
        shared_object = False
        while parent != -1:
            if parent in linked:
                shared_object = True
                break
            parent = sn[parent][1]
        if n != 4 or ref or shared_object or shared_s[(s,n)] != 1 or shared_m[(t,n)] != 1:
            continue
        x, y = struct.unpack('<f', before)[0], struct.unpack('<f', after)[0]
        # Exclude NaNs/infinities and subnormal interpretations of integer fields.
        # A finite normal float still does not establish the actual field type.
        if not all(math.isfinite(v) and (v == 0 or abs(v) >= 2**-126) for v in (x,y)):
            continue
        candidates.append({'object_index':i, 'object_hash':f'{a:08x}', 'field_hash':f'{b:08x}',
                           'float32_before_candidate':x, 'float32_after_candidate':y})
    return {'stock_sha256':digest(stock), 'modified_sha256':digest(modified),
            'fields_changed':changed, 'float_candidates':candidates,
            'unclassified_changes':changed-len(candidates)}


def compare_pairs(pairs):
    if not 1 <= len(pairs) <= 512:
        raise ValueError('expected 1..512 explicit matched pairs')
    rows = [compare(read(pathlib.Path(a)), read(pathlib.Path(b))) for a,b in pairs]
    identities = [(r['stock_sha256'], r['modified_sha256']) for r in rows]
    if len(identities) != len(set(identities)):
        raise ValueError('duplicate source pair')
    counts = Counter()
    for row in rows:
        # At most one vote per resource for a field identity.
        counts.update({(c['object_hash'],c['field_hash']) for c in row['float_candidates']})
    return {'schema':1, 'scope':'untyped scalar differences, not proven ADS fields',
            'resources':rows,
            'repeated_field_candidates':[{'object_hash':a,'field_hash':b,'resource_count':n}
                                         for (a,b),n in counts.most_common()],
            'game_writes':False, 'field_semantics_verified':False, 'game_effect_verified':False}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pair', nargs=2, action='append', required=True, metavar=('STOCK_FCB','MOD_FCB'))
    parser.add_argument('--output', required=True, type=pathlib.Path)
    args = parser.parse_args()
    report = compare_pairs(args.pair)
    # Never overwrite an existing report or an input file.
    with args.output.open('x', encoding='utf-8') as stream:
        json.dump(report, stream, indent=2, allow_nan=False)
        stream.write('\n')


if __name__ == '__main__':
    main()
