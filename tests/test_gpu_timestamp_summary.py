import importlib.util
from pathlib import Path
import tempfile
import unittest

spec=importlib.util.spec_from_file_location('stamps',Path(__file__).resolve().parents[1]/'scripts/summarize_gpu_timestamps.py')
module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
VALID='''# status=complete count=2 skipped=0 polls=1 frequency=1000 disjoint=0
draw,kind,count,cpu_call_ms,gpu_start,gpu_end,gpu_ms,ready
0,0,3,2,10,11,1,1
1,2,3,3,14,16,2,1
'''

class TimestampSummary(unittest.TestCase):
    def parse(self,text):
        with tempfile.TemporaryDirectory() as folder:
            p=Path(folder)/'capture.csv';p.write_text(text);return module.summarize(p)

    def test_separate_domains(self):
        r=self.parse(VALID)
        self.assertEqual(r['gpu_draw_intervals_ms'],3)
        self.assertEqual(r['cpu_draw_calls_ms'],5)
        self.assertEqual(r['gpu_envelope_ms'],6)
        self.assertEqual(r['between_draw_intervals_ms'],3)

    def test_reject_incomplete_or_invalid(self):
        for old,new in [('status=complete','status=pending'),('status=complete','status=overflow'),
                        ('skipped=0','skipped=1'),('disjoint=0','disjoint=1'),
                        ('frequency=1000','frequency=0'),('count=2','count=3'),
                        ('3,3,14,16,2,1','3,3,9,11,2,1'),
                        ('3,3,14,16,2,1','3,nan,14,16,2,1'),
                        ('3,3,14,16,2,1','3,3,14,16,2,0'),
                        ('3,3,14,16,2,1','3,3,14,16,2000,1')]:
            with self.subTest(new=new),self.assertRaises(ValueError):self.parse(VALID.replace(old,new))

if __name__=='__main__':unittest.main()
