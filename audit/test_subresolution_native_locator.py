"""Synthetic PE cases for the actual read-only SubResolution locator."""
import struct
import unittest
from subresolution_native_locator import locate, READER, LOAD

TEXT = 0x200
READER_AT = TEXT+0x50
LOAD_AT = TEXT+0x30

def image():
    b = bytearray(0x600)
    b[:2] = b"MZ"
    struct.pack_into("<I", b, 0x3c, 0x80)
    b[0x80:0x84] = b"PE\0\0"
    struct.pack_into("<HHIIIHH", b, 0x84, 0x8664, 2, 0, 0, 0, 0xf0, 0x2022)
    opt = 0x98
    struct.pack_into("<H", b, opt, 0x20b)
    struct.pack_into("<II", b, opt+56, 0x3000, 0x200)
    tab = opt+0xf0
    for i, (name, va, raw, flags) in enumerate((
        (b".text", 0x1000, 0x200, 0x60000020),
        (b".data", 0x2000, 0x400, 0xc0000040),
    )):
        at = tab+40*i
        b[at:at+len(name)] = name
        struct.pack_into("<IIII", b, at+8, 0x180, va, 0x200, raw)
        struct.pack_into("<I", b, at+36, flags)
    b[READER_AT:READER_AT+len(READER)] = READER
    b[LOAD_AT:LOAD_AT+3] = LOAD
    struct.pack_into("<i", b, LOAD_AT+3, 0x2020-(0x1030+7))
    return b

class NativeLocatorTests(unittest.TestCase):
    def test_candidate_and_no_activation(self):
        b = image()
        before = bytes(b)
        r = locate(b)
        self.assertEqual(bytes(b), before)
        self.assertEqual(r["status"], "static_candidate_unrecognized_build")
        self.assertEqual(r["reader_rva"], 0x1050)
        self.assertEqual(r["pointer_load_rva"], 0x1030)
        self.assertEqual(r["settings_pointer_slot_rva"], 0x2020)
        for key in ("known_build_sha256_matches", "instruction_boundaries_verified",
                    "live_pointer_verified", "native_geometry_verified", "activation_allowed"):
            self.assertFalse(r[key])

    def test_data_and_padding_are_not_code(self):
        b = image()
        b[0x440:0x440+len(READER)] = READER
        b[0x390:0x390+len(READER)] = READER
        self.assertEqual(locate(b)["reader_signature_matches"], 1)
        b[READER_AT] = 0
        self.assertEqual(locate(b)["status"], "reader_missing")

    def test_ambiguous_reader_and_load(self):
        b = image()
        b[0x290:0x290+len(READER)] = READER
        self.assertEqual(locate(b)["status"], "reader_ambiguous")
        b = image()
        b[0x240:0x243] = LOAD
        self.assertEqual(locate(b)["status"], "pointer_load_ambiguous")
        b = image()
        b[LOAD_AT] = 0
        self.assertEqual(locate(b)["status"], "pointer_load_missing")

    def test_bad_slots(self):
        for slot in (0x1010, 0x2021, 0x3000, -8, 0x2180):
            b = image()
            struct.pack_into("<i", b, LOAD_AT+3, slot-(0x1030+7))
            r = locate(b)
            self.assertEqual(r["status"], "pointer_slot_not_writable_data")
            self.assertIsNone(r["settings_pointer_slot_rva"])

    def test_signed_displacement_and_virtual_tail(self):
        b = image()
        tab = 0x98+0xf0
        struct.pack_into("<I", b, tab+12, 0x2000)
        struct.pack_into("<I", b, tab+40+12, 0x1000)
        struct.pack_into("<i", b, LOAD_AT+3, 0x1020-(0x2030+7))
        self.assertEqual(locate(b)["settings_pointer_slot_rva"], 0x1020)
        b = image()
        struct.pack_into("<I", b, tab+40+16, 0x10)
        self.assertEqual(locate(b)["settings_pointer_slot_rva"], 0x2020)

    def test_malformed_sections(self):
        tab = 0x98+0xf0
        for offset, value in ((tab+40+12, 0x1000), (tab+40+20, 0x200),
                              (tab+40+20, 0x590), (tab+12, 0xffffff00)):
            b = image()
            struct.pack_into("<I", b, offset, value)
            with self.assertRaises(ValueError):
                locate(b)
        for b in (b"", image()[:0x80], image()[:0x500]):
            with self.assertRaises(ValueError):
                locate(b)

if __name__ == "__main__":
    unittest.main()
