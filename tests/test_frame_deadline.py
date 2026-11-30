"""Exercise the actual frame benchmark and recorders without game assets."""
import csv,json,os,subprocess,tempfile,unittest
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
EXE=ROOT/'build/completion_probe/RelWithDebInfo/frame_deadline.exe'
class Deadline(unittest.TestCase):
 def run_case(self,folder,frames='1000',deadline='30',trigger=True,output_error=False,enabled=True,cycles=None,minimum=None,fast=False):
  p=Path(folder);env={k:v for k,v in os.environ.items() if not k.startswith(('PUNISHER_','RECOMP_'))}
  if enabled:
   env.update(PUNISHER_BENCH_CSV=str(p if output_error else p/'frames.csv'),PUNISHER_BENCH_TRIGGER=str(p/'trigger'),PUNISHER_BENCH_FRAMES=frames,PUNISHER_PFB_CAPTURE=str(p/'pfb.csv'),PUNISHER_CPU_CAPTURE=str(p/'cpu.json'))
   if deadline is not None:env['PUNISHER_BENCH_MAX_MS']=deadline
   if minimum is not None:env['PUNISHER_BENCH_MIN_MS']=minimum
   if cycles is not None:env['PUNISHER_BENCH_CYCLES']=cycles
  if fast:env['FRAME_TEST_FAST']='1'
  else:env.pop('FRAME_TEST_FAST',None)
  if trigger:(p/'trigger').touch()
  return subprocess.run([str(EXE)],env=env,capture_output=True,timeout=10)
 def test_partial_preserves_real_recorders(self):
  with tempfile.TemporaryDirectory() as d:
   r=self.run_case(d);p=Path(d)
   self.assertEqual(r.returncode,97,r.stderr)
   self.assertIn(b'[BENCH PARTIAL]',r.stderr);self.assertNotIn(b'[BENCH] completed',r.stderr)
   rows=list(csv.DictReader((p/'frames.csv').read_text().splitlines()))
   self.assertGreater(len(rows),0);self.assertLess(len(rows),1000)
   self.assertGreaterEqual(sum(float(x['frame_ms']) for x in rows),30)
   self.assertIn('complete=1',(p/'pfb.csv').read_text().splitlines()[0])
   self.assertTrue(json.loads((p/'cpu.json').read_text())['complete'])
 def test_full_count_stays_success(self):
  for deadline in [None,'30000']:
   with tempfile.TemporaryDirectory() as d:
    r=self.run_case(d,frames='2',deadline=deadline)
    self.assertEqual(r.returncode,0,r.stderr);self.assertNotIn(b'PARTIAL',r.stderr)
    self.assertEqual(len(list(csv.DictReader((Path(d)/'frames.csv').read_text().splitlines()))),2)
 def test_minimum_duration_extends_fast_frame_count(self):
  with tempfile.TemporaryDirectory() as d:
   r=self.run_case(d,frames='2',deadline=None,minimum='70')
   self.assertEqual(r.returncode,0,r.stderr)
   rows=list(csv.DictReader((Path(d)/'frames.csv').read_text().splitlines()))
   self.assertGreater(len(rows),2)
   self.assertGreaterEqual(sum(float(x['frame_ms']) for x in rows),70)
   self.assertIn(f'completed {len(rows)} flip intervals'.encode(),r.stderr)
 def test_minimum_still_requires_frame_count(self):
  with tempfile.TemporaryDirectory() as d:
   r=self.run_case(d,frames='10',deadline=None,minimum='1')
   self.assertEqual(r.returncode,0,r.stderr)
   self.assertEqual(len(list(csv.DictReader((Path(d)/'frames.csv').read_text().splitlines()))),10)
 def test_duration_row_capacity_is_partial_and_preserves_output(self):
  with tempfile.TemporaryDirectory() as d:
   r=self.run_case(d,frames='2',deadline=None,minimum='150000',fast=True)
   self.assertEqual(r.returncode,97,r.stderr)
   self.assertIn(b'[BENCH PARTIAL] row capacity',r.stderr)
   self.assertEqual(len(list(csv.DictReader((Path(d)/'frames.csv').read_text().splitlines()))),100000)
 def test_invalid_minimum_durations(self):
  for value in ['', '0', '-1','150001','abc','30junk','31']:
   with tempfile.TemporaryDirectory() as d:
    r=self.run_case(d,minimum=value)
    self.assertEqual(r.returncode,95,r.stderr)
    self.assertIn(b'invalid minimum duration',r.stderr)
 def test_invalid_deadlines(self):
  for value in ['','0','-1','30001','abc','30junk']:
   with tempfile.TemporaryDirectory() as d:
    r=self.run_case(d,deadline=value);self.assertEqual(r.returncode,95,r.stderr)
    self.assertFalse((Path(d)/'frames.csv').exists())
 def test_optional_cycles_and_unchanged_default_schema(self):
  for option in [None,'1']:
   with tempfile.TemporaryDirectory() as d:
    r=self.run_case(d,frames='4',deadline=None,cycles=option)
    self.assertEqual(r.returncode,0,r.stderr)
    rows=list(csv.DictReader((Path(d)/'frames.csv').read_text().splitlines()))
    self.assertEqual(len(rows),4)
    if option:
     for key in ['graphics_thread_cycles','game_thread_cycles']:
      self.assertTrue(all(int(row[key])>=0 for row in rows))
      self.assertGreater(sum(int(row[key]) for row in rows),0)
    else:self.assertNotIn('graphics_thread_cycles',rows[0])
 def test_invalid_cycle_option(self):
  for option in ['', '0', 'true', '11']:
   with tempfile.TemporaryDirectory() as d:
    r=self.run_case(d,cycles=option)
    self.assertEqual(r.returncode,95,r.stderr)
    self.assertIn(b'invalid cycle option',r.stderr)
 def test_output_error_still_fails(self):
  with tempfile.TemporaryDirectory() as d:
   r=self.run_case(d,output_error=True);self.assertEqual(r.returncode,95,r.stderr)
   self.assertIn(b'output open',r.stderr)
 def test_disabled_and_untriggered_do_not_capture(self):
  for enabled in [False,True]:
   with tempfile.TemporaryDirectory() as d:
    r=self.run_case(d,enabled=enabled,trigger=False)
    self.assertEqual(r.returncode,42,r.stderr);self.assertFalse((Path(d)/'pfb.csv').exists())
if __name__=='__main__':unittest.main()
