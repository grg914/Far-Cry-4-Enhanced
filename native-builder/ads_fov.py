"""Offline selective ADS FOV staging helper. No installation or engine calls.

Field identities are corroborated by local Golden Path replacement metadata
and decoded Weapons and Attachments 014 resources. This is not proof of
active stock resources or effective camera angles.
"""
import math
import pathlib
import runpy
import struct

layout = runpy.run_path(str(pathlib.Path(__file__).with_name('viewmodel.py')))['fcb_layout']
ADS_PATH = (0xA115F62D, 0x5B7C0249, 0xFC33DE57, 0xBB04E184)
ADS_SCENE = 0xED2BBBA7
ADS_NEAR = 0xC857C8DA


def stage_ads(raw, scene_pct=100, weapon_pct=100):
    """Scale original base ADS angles independently; 100 means preserve bytes.

    Preserve all nonselected fields, including hip-fire, drive-and-shoot,
    zoom attachment modifiers and sensitivity. No absolute universal angle.
    """
    scales = {ADS_SCENE: scene_pct, ADS_NEAR: weapon_pct}
    if any(type(v) is not int or not 75 <= v <= 125 or v % 5 for v in scales.values()):
        raise ValueError('ADS scale outside experimental 75..125% choices')
    ns, fs, ls = layout(raw)
    out = bytearray(raw)
    spans = []
    linked = {d for _, d in ls}
    for target, pct in scales.items():
        if pct == 100:
            continue
        found = []
        for row in fs:
            i, a, b, start, n, ref = row
            if b != target:
                continue
            ancestry = []
            cur = i
            while cur != -1:
                ancestry.append(cur)
                cur = ns[cur][1]
            if tuple(ns[j][0] for j in reversed(ancestry))[-4:] == ADS_PATH:
                found.append((row, ancestry))
        if len(found) != 1:
            raise ValueError('ADS field missing or ambiguous')
        row, ancestry = found[0]
        i, a, b, start, n, ref = row
        if n != 4 or ref or any(j in linked for j in ancestry):
            raise ValueError('ADS field shared or not Float32-sized')
        if any(other[3] < start+4 and start < other[3]+other[4] for other in fs if other != row):
            raise ValueError('ADS value overlaps another field')
        old = struct.unpack_from('<f', raw, start)[0]
        new = old * pct / 100
        if not math.isfinite(old) or not 0 < old < 180 or not 0 < new < 180:
            raise ValueError('ADS angle outside valid range')
        struct.pack_into('<f', out, start, new)
        spans.append((start, start+4))
    result = bytes(out)
    if layout(result) != (ns, fs, ls):
        raise ValueError('ADS structure changed')
    if any(a != b and not any(lo <= i < hi for lo, hi in spans)
           for i, (a, b) in enumerate(zip(raw, result))):
        raise ValueError('foreign edit')
    return result
