import unittest,tempfile,pathlib,xml.etree.ElementTree as ET,subprocess,sys
from stage import parse,defaults,settings_text,plan,stage,ROOT
class Tests(unittest.TestCase):
 def test_defaults(self):self.assertEqual(parse(settings_text(defaults())),defaults())
 def test_bad(self):
  for s in ('bad=1','hdr=off\nhdr=scrgb','peak_nits=2001','hdr=scrgb\nnatural=on','upscaler=performance','peak_nits=nan'):
   with self.subTest(s=s),self.assertRaises(ValueError):parse(s)
 def test_stage(self):
  with tempfile.TemporaryDirectory() as t:
   p=pathlib.Path(t);f=p/'original.xml';raw=b'<GamerProfile><RenderProfile ResolutionX="3840" DisableLoadingMip0="1"><CustomQuality><quality TextureQuality="low" WaterQuality="ultrahigh"/></CustomQuality></RenderProfile><SoundProfile Language="french"/></GamerProfile>';f.write_bytes(raw)
   o=stage(parse('texture=ultrahigh\nmip0=full\nnatural=on\nsharpness_pct=20'),f,p/'out');self.assertEqual(f.read_bytes(),raw);r=ET.parse(o/'GamerProfile.xml').getroot();self.assertEqual(r.find('RenderProfile').get('DisableLoadingMip0'),'0');self.assertEqual(r.find('RenderProfile/CustomQuality/quality').get('WaterQuality'),'ultrahigh');self.assertEqual(r.find('SoundProfile').get('Language'),'french');self.assertIn('Strength=0.2',(o/'reshade/Enhanced-SDR.ini').read_text());self.assertRaises(FileExistsError,stage,defaults(),f,o)
 def test_plan(self):
  p=plan(parse('hdr=scrgb\nupscaler=quality_m\ne3_lighting=on\nblood=on'));self.assertEqual(p['runtime_effective'],{'upscaler':'native','hdr':'off'});self.assertEqual(p['golden_packages'],['E3 2014 Lighting.a3']);self.assertEqual(p['native_builder_flags'],['--blood'])
 def test_menu_generator(self):
  p=ROOT/'menu/Enhanced.lua';original=p.read_bytes();subprocess.run([sys.executable,str(ROOT/'settings/generate_menu.py')],check=True);self.assertEqual(original,p.read_bytes())
if __name__=='__main__':unittest.main(verbosity=2)
