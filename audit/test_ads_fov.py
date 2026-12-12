import pathlib
import runpy
import struct
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
M = runpy.run_path(str(ROOT / 'native-builder/ads_fov.py'))


def node(name, fields=(), children=()):
    out = bytes([len(children)]) + struct.pack('<I', name) + bytes([len(fields)])
    for key, val in fields:
        out += struct.pack('<IB', key, 4) + struct.pack('<f', val)
    return out + b''.join(children)


def fixture(scene=40, near=60, valid=True, duplicate=False):
    ads = node(0xBB04E184 if valid else 123,
               [(0xED2BBBA7, scene), (0xC857C8DA, near)])
    children = [ads, ads] if duplicate else [ads]
    common = node(0xFC33DE57, [(0xDCD2897C, 65)], children)
    # Same field hash outside exact ADS ancestry: must remain untouched.
    root = node(0xA115F62D, [(0xED2BBBA7, 77)],
                [node(0x5B7C0249, [], [common])])
    return b'nbCF\x02\x00\x00\x00' + struct.pack('<II', 4 if duplicate else 3,
                                                  6 if duplicate else 4) + root


class AdsFovTests(unittest.TestCase):
    def test_independent_and_preserve(self):
        raw = fixture()
        self.assertEqual(M['stage_ads'](raw), raw)
        for scene, near, expected in [(75,100,[77,65,30,60]),
                                      (100,125,[77,65,40,75]),
                                      (125,75,[77,65,50,45])]:
            out = M['stage_ads'](raw, scene, near)
            self.assertEqual(M['layout'](out), M['layout'](raw))
            self.assertEqual([struct.unpack_from('<f',out,f[3])[0]
                              for f in M['layout'](out)[1]], expected)

    def test_refuse_wrong_path_duplicate_invalid_angle(self):
        for raw in (fixture(valid=False), fixture(duplicate=True),
                    fixture(scene=160), fixture(scene=float('nan'))):
            with self.assertRaises(ValueError):
                M['stage_ads'](raw, 125, 100)

    def test_strict_scale_choices(self):
        for v in (True, 74, 126, 101, 100.0, '100'):
            with self.assertRaises(ValueError):
                M['stage_ads'](fixture(), v, 100)


    def test_independent_sensitivity_and_angles(self):
        ads = node(0xBB04E184, [(0xED2BBBA7, 40), (0xC857C8DA, 60),
                                (0xDD39539B, 0.5)])
        common = node(0xFC33DE57, [(0xDD39539B, 1.0)], [ads])
        root = node(0xA115F62D, [], [node(0x5B7C0249, [], [common])])
        raw = b'nbCF\x02\x00\x00\x00' + struct.pack('<II', 3, 4) + root
        self.assertEqual(M['stage_ads'](raw), raw)
        for pct, expected in [(25,0.125),(100,0.5),(200,1.0)]:
            out = M['stage_ads'](raw, 125, 75, pct)
            self.assertEqual(M['layout'](out), M['layout'](raw))
            self.assertEqual([struct.unpack_from('<f',out,f[3])[0]
                              for f in M['layout'](out)[1]], [1,50,45,expected])
        for pct in (True, 24, 201, 101, 100.0, '100'):
            with self.assertRaises(ValueError):
                M['stage_ads'](raw, sensitivity_pct=pct)
        with self.assertRaises(ValueError):
            M['stage_ads'](fixture(), sensitivity_pct=150)
        for invalid in (0, -0.5, 1.01, float('nan')):
            bad = bytearray(raw)
            offset = M['layout'](raw)[1][-1][3]
            struct.pack_into('<f', bad, offset, invalid)
            with self.assertRaises(ValueError):
                M['stage_ads'](bytes(bad), sensitivity_pct=150)

    def test_stock_subset_transaction(self):
        from unittest.mock import patch
        keys={f'{i:016x}':(95,95) for i in range(240)}
        stock={k:fixture() for k in keys}
        bad=next(iter(keys));stock[bad]=fixture(valid=False)
        adapter={'pinned_targets':lambda _:keys,
                 'read_stock_targets':lambda base,targets:(stock,{'fixture':240}),
                 'aggregate_payloads':lambda edits:'fixture'}
        with patch.object(runpy,'run_path',return_value=adapter):
            edits,report=M['prepare_stock']('unused',{},125,100,100)
            self.assertEqual(len(edits),239)
            self.assertEqual(report['changed'],239)
            self.assertEqual(set(report['refused']),{bad})
            self.assertTrue(report['partial_scope'])
            self.assertFalse(report['dlss_compatibility_verified'])
            self.assertEqual(edits[next(k for k in edits)],M['stage_ads'](fixture(),125,100))
            with self.assertRaisesRegex(ValueError,'overlaps'):
                M['prepare_stock']('unused',{bad:'other'},125,100,100)
            with self.assertRaisesRegex(ValueError,'no eligible'):
                M['prepare_stock']('unused',{},100,100,150)
            with self.assertRaises(ValueError):
                M['prepare_stock']('unused',{},100,100,100)

if __name__ == '__main__':
    unittest.main()
