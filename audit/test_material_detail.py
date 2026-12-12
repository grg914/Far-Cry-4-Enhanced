import pathlib
import runpy
import unittest
import xml.etree.ElementTree as ET
ROOT=pathlib.Path(__file__).resolve().parent.parent
M=runpy.run_path(str(ROOT/'native-builder/material_detail.py'))

class MaterialDetailTest(unittest.TestCase):
    def test_scoped_edits(self):
        raw=b'<Profile><TextureResolution><quality id="ultrahigh" AlwaysMip0Loading="0" Other="7"/></TextureResolution><Post><quality id="ultrahigh" SSAOMaxDistance="100"/></Post></Profile>'
        offset=raw.index(b'AlwaysMip0Loading="0"')+len(b'AlwaysMip0Loading="')
        edit=('TextureResolution','AlwaysMip0Loading',offset,'0','1')
        out=M['patch_bytes'](raw,[edit])
        self.assertEqual(out,raw[:offset]+b'1'+raw[offset+1:])
        self.assertEqual(ET.fromstring(out).find('Post/quality').get('SSAOMaxDistance'),'100')
        with self.assertRaises(ValueError):
            M['patch_bytes'](raw,[('Post','AlwaysMip0Loading',offset,'0','1')])
        with self.assertRaises(ValueError):
            M['patch_bytes'](raw,[('TextureResolution','AlwaysMip0Loading',offset+1,'0','1')])
        with self.assertRaises(ValueError):
            M['patch_bytes'](raw,[edit,edit])
        with self.assertRaises(ValueError):
            M['patch_bytes'](raw,[('TextureResolution','AlwaysMip0Loading',offset,'0','10')])
    def test_pins_and_overlap(self):
        for mip,terrain in [(True,False),(False,True),(True,True),(False,False),(1,False)]:
            with self.assertRaises(ValueError):
                M['stage'](b'<Profile/>',mip,terrain)
        with self.assertRaisesRegex(ValueError,'overlaps'):
            M['prepare']('missing',{M['KEY']:'graphics'},True,False)

if __name__=='__main__':
    unittest.main()
