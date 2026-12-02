import runpy, pathlib, unittest
class Tests(unittest.TestCase):
    def setUp(self):self.classify=runpy.run_path(str(pathlib.Path(__file__).with_name('native_pipeline.py')))['classify']
    def test_temporal(self):self.assertIn('temporal_scene', self.classify({'MotionVectorsTexture','SceneColorTexture','SceneColorPreviousFrameTexture'}))
    def test_no_false_temporal(self):self.assertNotIn('temporal_scene',self.classify({'MotionVectorsTexture','SceneColorTexture'}))
    def test_hdr(self):self.assertEqual(self.classify({'LuminanceSampler'}),['hdr_candidate'])
    def test_empty(self):self.assertEqual(self.classify(set()),[])
if __name__=='__main__':unittest.main()
