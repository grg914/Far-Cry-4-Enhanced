import hashlib
import struct
import unittest
from unittest.mock import patch

from test_game_preflight import fixture
from latewarp_inventory import inventory, OPS


def synthetic(api="D3D11", forward=False, missing=None):
    d = bytearray(fixture())
    opt = 0x98
    struct.pack_into("<H", d, 0x84 + 18, 0x2000)
    struct.pack_into("<II", d, opt + 56, 0x2000, 0x200)
    struct.pack_into("<I", d, opt + 240 + 36, 0x60000020)
    ops = [op for op in (*OPS, "Init_Ext") if op != missing]
    n = len(ops)
    # Named export table and strings in a bounded directory, code outside.
    struct.pack_into("<II", d, opt + 112, 0x1200, 0x300)
    struct.pack_into("<IIHHIIIIIII", d, 0x400, 0, 0, 0, 0, 0,
                     1, n, n, 0x1240, 0x1260, 0x1280)
    at = 0x4a0
    for i, op in enumerate(ops):
        name = ("NVSDK_NGX_" + api + "_" + op).encode() + b"\0"
        struct.pack_into("<I", d, 0x440 + 4*i, 0x14e0 if forward and i == 0 else 0x1500 + i*4)
        struct.pack_into("<I", d, 0x460 + 4*i, 0x1000 + at - 0x200)
        struct.pack_into("<H", d, 0x480 + 2*i, i)
        d[at:at+len(name)] = name
        at += len(name)
    if forward:
        d[0x6e0:0x6e0+len(b"other.Function\0")] = b"other.Function\0"
    return bytes(d)


class LatewarpInventoryTests(unittest.TestCase):
    def test_native_surface_not_support(self):
        data = synthetic()
        with patch("latewarp_inventory.REVIEWED_SHA256", hashlib.sha256(data).hexdigest()):
            result = inventory(data)
        self.assertTrue(result["reviewed_hash_matches"])
        self.assertTrue(result["api_exports"]["D3D11"]["named_code_core_and_init"])
        self.assertFalse(result["api_exports"]["D3D12"]["named_code_core_and_init"])
        self.assertIsNone(result["native_d3d11_supported"])
        self.assertFalse(result["authenticode_verified"])
        self.assertFalse(result["license_verified"])
        self.assertFalse(result["activation_allowed"])
        self.assertFalse(result["runtime_executed"])

    def test_d3d12_only(self):
        result = inventory(synthetic("D3D12"))
        self.assertFalse(result["reviewed_hash_matches"])
        self.assertTrue(result["api_exports"]["D3D12"]["named_code_core_and_init"])
        self.assertFalse(result["api_exports"]["D3D11"]["named_code_core_and_init"])

    def test_forwarder_not_code(self):
        result = inventory(synthetic(forward=True))["api_exports"]["D3D11"]
        self.assertEqual(result["entries"][OPS[0]]["kind"], "forwarder")
        self.assertFalse(result["named_code_core_and_init"])

    def test_missing_export(self):
        result = inventory(synthetic(missing="EvaluateFeature"))["api_exports"]["D3D11"]
        self.assertEqual(result["entries"]["EvaluateFeature"]["kind"], "missing")
        self.assertFalse(result["named_code_core_and_init"])

    def test_malformed_and_non_dll_refused(self):
        with self.assertRaises(ValueError):
            inventory(b"MZ")
        with self.assertRaises(ValueError):
            inventory(fixture())
        data = bytearray(synthetic())
        struct.pack_into("<H", data, 0x480, 99)
        with self.assertRaises(ValueError):
            inventory(bytes(data))


if __name__ == "__main__":
    unittest.main()
