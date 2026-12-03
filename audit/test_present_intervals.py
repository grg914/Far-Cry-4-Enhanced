import unittest
from analyze_runtime_report import summarize_present_intervals as summarize

class PresentTests(unittest.TestCase):
    def test_old_and_empty(self):
        self.assertIsNone(summarize(None))
        self.assertEqual(summarize({"frequency":0,"dropped":0,"discontinuities":0,"ticks":[]})["sample_count"],0)
    def test_stalls_and_percentiles(self):
        r=summarize({"frequency":1000,"dropped":0,"discontinuities":1,"ticks":[10]*98+[100,4000]})
        self.assertEqual(r["p50_ms"],10)
        self.assertEqual(r["p95_ms"],10)
        self.assertEqual(r["p99_ms"],100)
        self.assertEqual(r["max_ms"],4000)
        self.assertEqual(r["one_percent_low_fps"],.25)
        self.assertAlmostEqual(r["average_fps"],100000/5080)
        self.assertFalse(r["benchmark_comparability_verified"])
    def test_short_sample(self):
        self.assertIsNone(summarize({"frequency":1000,"dropped":0,"discontinuities":0,"ticks":[16]})["one_percent_low_fps"])
    def test_invalid(self):
        base={"frequency":1000,"dropped":0,"discontinuities":0,"ticks":[16]}
        for k,v in (("frequency",0),("ticks",[0]),("ticks",[True]),("ticks",[1]*4097),("dropped",1),("discontinuities",-1)):
            with self.subTest(k=k,v=v),self.assertRaises(ValueError):summarize({**base,k:v})
if __name__=="__main__":unittest.main()
