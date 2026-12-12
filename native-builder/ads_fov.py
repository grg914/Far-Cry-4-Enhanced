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
# Competent Weapons 1.4: CRC32 of fLookSensitivityFactor, repeated in hip
# and IronSight blocks. Only the latter is eligible for this helper.
ADS_SENSITIVITY = 0xDD39539B


def stage_ads(raw, scene_pct=100, weapon_pct=100, sensitivity_pct=100):
    """Scale original base ADS angles independently; 100 means preserve bytes.

    Preserve all nonselected fields, including hip-fire, drive-and-shoot,
    zoom attachment modifiers and general look sensitivity. The optional
    ADS sensitivity factor scales only the IronSight field. No absolute
    universal angle or sensitivity value.
    """
    scales = {ADS_SCENE: scene_pct, ADS_NEAR: weapon_pct}
    if any(type(v) is not int or not 75 <= v <= 125 or v % 5 for v in scales.values()):
        raise ValueError('ADS scale outside experimental 75..125% choices')
    if type(sensitivity_pct) is not int or not 25 <= sensitivity_pct <= 200 or sensitivity_pct % 5:
        raise ValueError('ADS sensitivity outside experimental 25..200% choices')
    scales[ADS_SENSITIVITY] = sensitivity_pct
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
        if target == ADS_SENSITIVITY:
            # Restrict initial experiment to the observed reference domain.
            # This is a staging policy, not an established engine limit.
            if not math.isfinite(old) or not 0 < old <= 1 or not 0 < new <= 2:
                raise ValueError('ADS sensitivity factor outside observed domain')
        elif not math.isfinite(old) or not 0 < old < 180 or not 0 < new < 180:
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


def prepare_stock(base, chosen, scene_pct, weapon_pct, sensitivity_pct):
    """Experimental stock subset, never silently claim all weapons.

    Reuse the authenticated 240-target inventory; values in pinned_targets
    are NOT applied. Each changed resource passes all requested ADS fields
    atomically. Refused targets are left in the original lower archive.
    """
    if any(type(v) is not int or v % 5 or not lo <= v <= hi
           for v,lo,hi in ((scene_pct,75,125),(weapon_pct,75,125),(sensitivity_pct,25,200))):
        raise ValueError('invalid ADS scale request')
    if (scene_pct,weapon_pct,sensitivity_pct)==(100,100,100):
        raise ValueError('no ADS edits requested')
    view = runpy.run_path(str(pathlib.Path(__file__).with_name('viewmodel.py')))
    targets = view['pinned_targets'](95)
    if set(targets) & set(chosen):
        raise ValueError('ADS overlaps selected native resources')
    stock, counts = view['read_stock_targets'](base, targets)
    if set(stock)!=set(targets) or len(stock)!=240:
        raise ValueError('ADS stock inventory mismatch')
    edits, refused, unchanged = {}, {}, []
    for key,raw in sorted(stock.items()):
        try:
            edited = stage_ads(raw, scene_pct, weapon_pct, sensitivity_pct)
        except ValueError as e:
            refused[key] = str(e)
            continue
        if edited == raw:
            unchanged.append(key)
        else:
            edits[key] = edited
    if not edits:
        raise ValueError('no eligible changed ADS stock targets; no archive staged')
    return edits, {'inventory':len(stock),'sources':counts,
                   'requested_pct':{'scene':scene_pct,'weapon':weapon_pct,'sensitivity':sensitivity_pct},
                   'changed':len(edits),'changed_keys':sorted(edits),
                   'unchanged_keys':unchanged,'refused':refused,
                   'output_payload_aggregate_sha256':view['aggregate_payloads'](edits),
                   'partial_scope':bool(refused),'staged':True,
                   'archive_precedence_verified':False,'game_effect_verified':False,
                   'dlss_compatibility_verified':False}
