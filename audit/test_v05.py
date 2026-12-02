import importlib.util,json,pathlib,unittest
root=pathlib.Path(__file__).parent
spec=importlib.util.spec_from_file_location('reader',root/'read_probe.py');reader=importlib.util.module_from_spec(spec);spec.loader.exec_module(reader)
spec=importlib.util.spec_from_file_location('modes',root/'txaa_modes.py');modes=importlib.util.module_from_spec(spec);spec.loader.exec_module(modes)
report=json.loads((root/'txaa-modes.json').read_text())
class Test(unittest.TestCase):
    def test_modes(self):
        self.assertEqual([v['mode'] for v in report['shader_variants']],list(range(12)))
        self.assertFalse(report['dlss_activation_allowed'])
        self.assertEqual(report['shader_variants'][10]['slot1_candidate'],'motion')
    def test_invalid_hash(self):
        with self.assertRaises(ValueError):modes.analyze(b'DXBC')
    def test_parser(self):
        s='call=1 mode=10 viewport_candidate=2560.000,1440.000\n'
        def view(k,n):return f'  {k} present=1 size=2560x1440 format=10 viewFormat=10 viewDimension=4 samples={n} mips=1 array=1 bind=0x28\n'
        s+=view('target',1)+view('ps0',2)+view('ps1',1)+view('ps2',1)
        x=reader.parse(s,report)['samples'][0];self.assertEqual(x['status'],'candidate_metadata_matches');self.assertFalse(x['dlss_activation_allowed'])
        self.assertEqual(reader.parse(s.replace('mode=10','mode=11'),report)['samples'][0]['status'],'incompatible_or_missing')
        self.assertEqual(reader.parse(s.replace('mode=10','mode=12'),report)['samples'][0]['status'],'unknown_mode')
        self.assertEqual(reader.parse(s.split('  ps2')[0],report)['samples'][0]['status'],'incompatible_or_missing')
if __name__=='__main__':unittest.main()
