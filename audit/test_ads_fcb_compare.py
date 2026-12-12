import pathlib
import runpy
import struct
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
M = runpy.run_path(str(ROOT / 'audit/ads_fcb_compare.py'))


def fcb(fields, obj=0x12345678):
    raw = b'nbCF\x02\x00\x00\x00' + struct.pack('<II', 0, len(fields))
    raw += b'\x00' + struct.pack('<I', obj) + bytes([len(fields)])
    for key, value in fields:
        raw += struct.pack('<IB', key, len(value)) + value
    return raw


def fl(x):
    return struct.pack('<f', x)


class AdsCompareTests(unittest.TestCase):
    def test_only_changed_scalar_candidates(self):
        a = fcb([(1, fl(0.5)), (2, fl(55)), (3, b'abc'), (4, fl(42))])
        b = fcb([(1, fl(0.8)), (2, fl(60)), (3, b'def'), (4, fl(42))])
        row = M['compare'](a, b)
        self.assertEqual(row['fields_changed'], 3)
        self.assertEqual(row['unclassified_changes'], 1)
        self.assertEqual([c['field_hash'] for c in row['float_candidates']], ['00000001','00000002'])
        self.assertEqual(row['float_candidates'][1]['float32_after_candidate'], 60)
        self.assertNotEqual(row['stock_sha256'], row['modified_sha256'])

    def test_reject_structure_and_nonfloat(self):
        a = fcb([(1, struct.pack('<I', 1))])
        b = fcb([(1, struct.pack('<I', 2))])
        self.assertEqual(M['compare'](a,b)['float_candidates'], [])
        with self.assertRaises(ValueError):
            M['compare'](a, fcb([(2, fl(60))]))
        with self.assertRaises(ValueError):
            M['compare'](a, b[:-1])

    def test_pair_aggregation_no_duplicates(self):
        with tempfile.TemporaryDirectory() as tmp:
            p = pathlib.Path(tmp)
            pairs = []
            for i in range(2):
                a,b = p/f'a{i}', p/f'b{i}'
                a.write_bytes(fcb([(1, fl(55+i))]))
                b.write_bytes(fcb([(1, fl(60+i))]))
                pairs.append((a,b))
            report = M['compare_pairs'](pairs)
            self.assertEqual(report['repeated_field_candidates'][0]['resource_count'], 2)
            self.assertFalse(report['field_semantics_verified'])
            self.assertFalse(report['game_writes'])
            with self.assertRaises(ValueError):
                M['compare_pairs']([pairs[0], pairs[0]])


if __name__ == '__main__':
    unittest.main()
