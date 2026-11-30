import importlib.util
import json
from pathlib import Path
import subprocess
import tempfile
import unittest
ROOT=Path(__file__).resolve().parents[1]
spec=importlib.util.spec_from_file_location('pfb',ROOT/'scripts/summarize_pfb.py');pfb=importlib.util.module_from_spec(spec);spec.loader.exec_module(pfb)
class PfbControls(unittest.TestCase):
 def test_native_recorder_and_overflow(self):
  with tempfile.TemporaryDirectory() as folder:
   for mode in ['pfb','pfb-overflow']:
    path=Path(folder)/(mode+'.csv')
    run=subprocess.run([str(ROOT/'build/native/RelWithDebInfo/test_cpu_capture.exe'),mode,str(path)],capture_output=True,text=True,timeout=15)
    self.assertEqual(run.returncode,0,run.stdout+run.stderr)
    if mode=='pfb':
     r=pfb.analyze(path);self.assertEqual(r['paired_entry_to_ack_upper_bound']['count'],1);self.assertEqual(r['ambiguous_requests'],0)
    else:
     with self.assertRaisesRegex(ValueError,'Incomplete'):pfb.analyze(path)
     prefix=pfb.analyze(path,allow_prefix=True);self.assertFalse(prefix['complete_capture']);self.assertTrue(prefix['prefix_only'])
 @unittest.skipUnless((ROOT/'build/pfb_probe/RelWithDebInfo/pfb_probe.exe').is_file(),'Build tools/pfb_probe first')
 def test_sparse_matches_full_and_preserves_outputs(self):
  with tempfile.TemporaryDirectory() as folder:
   path=Path(folder)/'sparse.csv'
   run=subprocess.run([str(ROOT/'build/pfb_probe/RelWithDebInfo/pfb_probe.exe'),'deterministic',str(path)],capture_output=True,text=True,timeout=10)
   self.assertEqual(run.returncode,0,run.stdout+run.stderr)
   sparse,full=pfb.analyze(path),pfb.analyze(str(path)+'.full.csv')
   for key in ('paired_entry_to_ack_upper_bound','atomic_ack_bracket','exclusive_worker_phase_during_paired_wait_ms','pending_poll_span_overlap_with_paired_wait_ms','completion_queries'):
    self.assertEqual(sparse[key],full[key],key)
   self.assertIsNone(sparse['exclusive_worker_phase_whole_capture_ms'])
   self.assertLess(sparse['events'],full['events']/10)
   original=path.read_bytes()
   repeat=subprocess.run([str(ROOT/'build/pfb_probe/RelWithDebInfo/pfb_probe.exe'),'deterministic',str(path)],capture_output=True,text=True,timeout=10)
   self.assertNotEqual(repeat.returncode,0);self.assertEqual(original,path.read_bytes())
 def test_exclusive_partition_and_nested_pending(self):
  with tempfile.TemporaryDirectory() as folder:
   path=Path(folder)/'test.csv';path.write_text('# frequency=1000 game=1 worker=2 complete=1 flip_pacing=unset\nticks,kind,value\n0,11,0\n10,0,0\n20,2,1\n30,2,3\n32,7,0\n38,8,0\n40,9,0\n40,2,0\n45,3,0\n46,1,0\n50,12,0\n')
   r=pfb.analyze(path);self.assertEqual(r['paired_entry_to_ack_upper_bound']['total_ms'],36)
   self.assertEqual(sum(r['exclusive_worker_phase_during_paired_wait_ms'].values()),36)
   self.assertEqual(r['pending_poll_span_overlap_with_paired_wait_ms'],6)
   self.assertEqual(r['last_false_to_ready_observation']['total_ms'],2)
if __name__=='__main__':unittest.main()
