import struct,unittest,json
from lua_native_references import scan,read_index,PINS,ROOT
class LuaNativeReferenceTests(unittest.TestCase):
    def test_exact_tokens_and_kind(self):
        r=scan(b"\x1bLua\x00GetPlayerNearFOV\x00SetPlayerFOV\x00NotGetPlayerFOV\x00UISetElementVariableFloatExtra")
        self.assertEqual(r["kind"],"compiled_lua")
        self.assertEqual(r["symbols"],["GetPlayerNearFOV","SetPlayerFOV"])
        self.assertEqual(scan(b"-- UILoadMovie\n")["symbols"],["UILoadMovie"])
        self.assertEqual(scan(b"opaque")["kind"],"unclassified")
    def test_targeted_index_and_bounds(self):
        entry=struct.pack("<5I",1,2,0,1,8)
        raw=struct.pack("<6I",0x46415432,9,769,0,0,1)+entry+bytes(8)
        self.assertEqual(read_index(raw,{"0000000100000002"},1,12),{"0000000100000002":(0,4,8)})
        self.assertEqual(read_index(raw,{"ffffffffffffffff"},1,12),{})
        with self.assertRaises(ValueError):read_index(raw,{"0000000100000002"},1,11)
    def test_pinned_target_counts(self):
        m=json.loads((ROOT/"audit/lua-native-targets.json").read_text(encoding="utf-8"))
        for name,(_,_,_,count) in PINS.items():
            keys=m["archives"][name]["keys"]
            self.assertEqual(len(keys),count)
            self.assertEqual(len(set(keys)),count)
if __name__=="__main__":unittest.main()
