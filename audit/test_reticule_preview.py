import struct
import hashlib
import copy
import json
import tempfile
import unittest
from pathlib import Path

from reticule_preview import ALPHA_ZERO, KEY, preview, sources, tag, read_selection


def place(name, depth, flags=38, matrix=b"\x00", alpha=b""):
    return tag(26, struct.pack("<BHH", flags, depth, 77) + matrix + alpha + name + b"\0")


def bars(prefix=b"reticule_", alpha=b""):
    return b"".join(place(prefix+name, i+1, 46 if alpha else 38, alpha=alpha)
                    for i, name in enumerate((b"left", b"right", b"up", b"down")))


def movie(body, nested=True):
    end = tag(1, b"")+tag(0, b"")
    if nested:
        body = tag(39, struct.pack("<HH", 5, 1)+body+end)
    data = b"\x08\x00\x00\x18\x01\x00"+body+end
    return b"UEF\x08"+struct.pack("<I", len(data)+8)+data


class ReticuleTests(unittest.TestCase):
    def test_only_instance_alpha(self):
        untouched = place(b"center", 5)+place(b"map_icons", 6)
        bits = f"{int.from_bytes(ALPHA_ZERO, 'big'):048b}"
        self.assertEqual(bits[:6], "011010")
        self.assertEqual([int(bits[i:i+10], 2) for i in range(6, 46, 10)], [256, 256, 256, 0])
        for nested in (True, False):
            for prefix in (b"reticule_", b"CrossHairLine", b"Reticle_Bar_"):
                report, result = preview(movie(bars(prefix)+untouched, nested))
                self.assertEqual(result, movie(bars(prefix, ALPHA_ZERO)+untouched, nested))
                self.assertFalse(report["deployable"])
                self.assertEqual(report["depths"], [1, 2, 3, 4])
                self.assertIsNone(preview(result)[1])

    def test_reject_ambiguous_or_dynamic(self):
        self.assertIsNone(preview(movie(bars(), False).replace(b"\x00\x18\x01\x00", b"\x00\x18\x02\x00", 1))[1])
        for data in (bars()+bars(), bars()+place(b"dot", 1), bars()+tag(28, b"\x02\0"),
                     bars()+tag(26, b"\x01\x01\x00"), bars()+tag(70, b""),
                     bars().replace(b"up", b"xx"),
                     bars().replace(b"reticule", b"crossbar", 1), bars()+tag(1, b""),
                     bars()+tag(39, struct.pack("<HH", 8, 1)+bars()+tag(1, b"")+tag(0, b""))):
            self.assertIsNone(preview(movie(data))[1])

    def test_truncated(self):
        for data in (movie(bars())[:-1], movie(tag(26, b"\x26\x01\0\x07\0\xff"))):
            with self.assertRaises(ValueError):
                preview(data)

    def test_literal_inventory_and_exact_selection(self):
        names = (b"armA", b"armB", b"armC", b"armD")
        untouched = place(b"dot", 5)+place(b"scope", 6)
        original = movie(b"".join(place(n, i+1) for i,n in enumerate(names))+untouched)
        report, result = preview(original, inventory=True)
        self.assertIsNone(result)
        sprite = next(t for t in report["timelines"] if t["sprite"] == 5)
        self.assertTrue(sprite["simple_single_frame"])
        self.assertEqual([p["name"] for p in sprite["placements"]], [n.decode() for n in names]+["dot","scope"])
        selection = dict(source_sha256=hashlib.sha256(original).hexdigest(), sprite=5,
                         instances=[dict(depth=i+1,character=77,name=n.decode()) for i,n in enumerate(names)])
        report, result = preview(original, selection=selection)
        self.assertEqual(result, movie(b"".join(place(n,i+1,46,alpha=ALPHA_ZERO) for i,n in enumerate(names))+untouched))
        self.assertFalse(report["deployable"])
        self.assertEqual(report["selection_mode"], "exact")
        for key, value in (("depth", 99), ("character", 78), ("name", "arma")):
            bad=copy.deepcopy(selection)
            bad["instances"][0][key]=value
            self.assertIsNone(preview(original, selection=bad)[1])
        bad=copy.deepcopy(selection);bad["sprite"]=None
        self.assertIsNone(preview(original, selection=bad)[1])
        bad=copy.deepcopy(selection);bad["source_sha256"]="0"*64
        with self.assertRaises(ValueError):
            preview(original, selection=bad)
        bad=copy.deepcopy(selection);bad["instances"][1]["depth"]=1
        with self.assertRaises(ValueError):
            preview(original, selection=bad)
        with tempfile.TemporaryDirectory() as directory:
            path=Path(directory)/"private.json"
            path.write_text(json.dumps(selection))
            self.assertEqual(read_selection(path), selection)
            path.write_text('{"sprite":5,"sprite":6}')
            with self.assertRaises(ValueError):
                read_selection(path)

    def test_inventory_unsupported_and_duplicate_sprite(self):
        raw=movie(bars()+tag(28,b"\x02\0"))
        report, result=preview(raw, inventory=True)
        self.assertIsNone(result)
        sprite=next(t for t in report["timelines"] if t["sprite"] == 5)
        self.assertFalse(sprite["simple_single_frame"])
        self.assertIn("placement_or_removal_28",sprite["blockers"])
        end=tag(1,b"")+tag(0,b"")
        duplicate=movie(tag(39,struct.pack("<HH",5,1)+bars()+end)+tag(39,struct.pack("<HH",5,1)+end),False)
        report,result=preview(duplicate,inventory=True)
        self.assertTrue(report["duplicate_sprite_ids"])
        self.assertIsNone(result)

    def test_archive_identity(self):
        self.assertEqual(KEY, "95366a52efbcfdcd")
        raw = movie(bars())
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            row = struct.pack("<5I", int(KEY[:8], 16), int(KEY[8:], 16), 0, 1, len(raw))
            fat = struct.pack("<6I", 0x46415432, 9, 0, 0, 0, 1)+row+bytes(8)
            for archive in ("common", "patch"):
                (root/(archive+".fat")).write_bytes(fat)
                (root/(archive+".dat")).write_bytes(bytes(4)+raw)
            self.assertEqual(list(sources(root)), [("common", raw), ("patch", raw)])
            self.assertEqual((root/"common.dat").read_bytes(), bytes(4)+raw)
