import pathlib, runpy, struct, unittest
ROOT=pathlib.Path(__file__).resolve().parent.parent
v=runpy.run_path(str(ROOT/'native-builder/vehicle_fov.py'))
view=runpy.run_path(str(ROOT/'native-builder/viewmodel.py'))

class VehicleFovTests(unittest.TestCase):
    def test_selection_disjoint_from_viewmodel(self):
        self.assertEqual(v['selected'](120,110),{'vehicle':120,'mount':110})
        self.assertEqual(v['selected'](None,None),{})
        self.assertEqual(len(v['KEYS']['vehicle']),95)
        self.assertEqual(len(v['KEYS']['mount']),10)
        self.assertFalse(set.union(*v['KEYS'].values()) & view['pinned_targets'](95).keys())
        for value in (74,121,101,True,'120'):
            with self.assertRaises(ValueError):v['selected'](value,None)
    def test_shared_editor_and_unrelated_value(self):
        pairs=v['PAIRS']
        # Uncompressed root with three unique fields.
        raw=b'nbCF\x02\x00\x00\x00'+struct.pack('<II',0,3)
        raw+=b'\x00'+struct.pack('<I',pairs[0][0])+b'\x03'
        for field,val in ((pairs[0][1],85),(pairs[1][1],115),(123,42)):
            raw+=struct.pack('<IBf',field,4,val)
        out=view['edit_fields'](raw,dict.fromkeys(pairs,120))
        self.assertEqual(view['fcb_layout'](raw),view['fcb_layout'](out))
        self.assertEqual(out[-9:],raw[-9:])
        for _,a,b,start,_,_ in view['fcb_layout'](out)[1]:
            if (a,b) in pairs:self.assertEqual(struct.unpack_from('<f',out,start)[0],120)
        with self.assertRaises(ValueError):view['edit_fields'](raw,dict.fromkeys(pairs,121))
        with self.assertRaises(ValueError):view['edit_fields'](raw,{(0,0):120})
    def test_aggregate_order(self):
        self.assertEqual(v['aggregate']({'b':'2','a':'1'}),v['sha'](b'a1b2'))

if __name__=='__main__':unittest.main()
