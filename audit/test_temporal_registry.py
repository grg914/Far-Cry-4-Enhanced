import unittest,json,copy
from generate_temporal_registry import generate,ROOT
class RegistryTest(unittest.TestCase):
    def setUp(self): self.e=json.loads((ROOT/'audit/native-pipeline-evidence.json').read_text())
    def test_real(self):
        text=generate(self.e)
        self.assertEqual(text,(ROOT/'src/temporal_registry.inc').read_text())
        self.assertEqual(text.count('{"'),12)
        self.assertEqual(text.count('{0, 1, 2, 3, 4, 0}'),8)
        self.assertEqual(text.count('{0, 1, 2, 3, -1, -1}'),4)
    def test_bad_slot(self):
        s=next(s for s in self.e['candidates'] if 'temporal_scene' in s['labels']);next(b for b in s['bindings'] if b['name']=='SceneColorTexture')['slot']=128
        with self.assertRaises(ValueError):generate(self.e)
    def test_duplicate(self):
        s=copy.deepcopy(next(s for s in self.e['candidates'] if 'temporal_scene' in s['labels']));next(b for b in s['bindings'] if b['name']=='SceneColorTexture')['slot']=15;self.e['candidates'].append(s)
        with self.assertRaises(ValueError):generate(self.e)
if __name__=='__main__':unittest.main()
