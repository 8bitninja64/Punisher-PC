import importlib.util
import json
import os
from pathlib import Path
import subprocess
import shutil
import tempfile
import time
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('cpu_capture', ROOT/'scripts/summarize_cpu_capture.py')
cpu = importlib.util.module_from_spec(spec)
spec.loader.exec_module(cpu)
EXE = ROOT/'build/native/RelWithDebInfo/test_cpu_capture.exe'


@unittest.skipUnless(os.name == 'nt' and EXE.exists(), 'Build the Windows CPU capture probe first')
class CpuCapture(unittest.TestCase):
    def test_pair_separates_threads_and_aligns_clocks(self):
        with tempfile.TemporaryDirectory() as folder:
            output=Path(folder)/'pair.json'
            run=subprocess.run([str(EXE),'pair',str(output)],capture_output=True,text=True,timeout=10)
            self.assertEqual(run.returncode,0,run.stdout+run.stderr)
            game=Path(str(output)+'.game.json')
            a,b=(json.loads(p.read_text()) for p in (output,game))
            self.assertNotEqual(a['thread_id'],b['thread_id'])
            self.assertEqual(a['frequency'],b['frequency'])
            self.assertLess(max(a['begin'],b['begin']),min(a['end'],b['end']))
            for path,hot in ((output,'capture_hot_b'),(game,'capture_hot_a')):
                summary=cpu.analyze(path,EXE,cpu.digest(EXE),cpu.digest(EXE.with_suffix('.pdb')))
                self.assertGreater(dict(summary['first_application']).get(hot,0),5)
                self.assertEqual(summary['failed_samples'],0)

    def test_capture_controls_resume_and_resolve_actual_hot_functions(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            normal = root/'normal.json'
            child = subprocess.Popen([str(EXE), 'normal', str(normal)], stdout=subprocess.PIPE,
                                     stderr=subprocess.STDOUT, text=True, creationflags=subprocess.CREATE_NO_WINDOW)
            try:
                time.sleep(.1)
                self.assertIsNone(child.poll())
                self.assertFalse(normal.exists(), 'No disk output while collecting')
                output = child.communicate(timeout=10)[0]
            finally:
                if child.poll() is None:
                    child.kill(); child.wait()
            self.assertEqual(child.returncode, 0, output)
            expected_exe, expected_pdb = cpu.digest(EXE), cpu.digest(EXE.with_suffix('.pdb'))
            result = cpu.analyze(normal, EXE, expected_exe, expected_pdb)
            self.assertGreaterEqual(result['samples'], 20)
            self.assertEqual(result['failed_samples'], 0)
            self.assertEqual(result['truncated_unwinds'], 0)
            self.assertEqual(result['depth_limited_stacks'], 0)
            names = dict(result['first_application'])
            self.assertGreater(names.get('capture_hot_a', 0), 2)
            self.assertGreater(names.get('capture_hot_b', 0), 2)
            archived = root/'archive'; archived.mkdir()
            for source in (EXE, EXE.with_suffix('.pdb')):
                shutil.copy2(source, archived/source.name)
            relocated = cpu.analyze(normal, archived/EXE.name, expected_exe, expected_pdb, captured_executable=EXE)
            self.assertEqual(result['first_application'], relocated['first_application'])
            with self.assertRaisesRegex(ValueError, 'differ'):
                cpu.analyze(normal, EXE, '0'*64, expected_pdb)
            before = normal.read_bytes()
            for label, mode, target in [('limit', 'limit', root/'limit.json'),
                                        ('disabled', 'disabled', root/'disabled.json'),
                                        ('bad-path', 'invalid-path', root/'missing'/'capture.json'),
                                        ('no-overwrite', 'invalid-path', normal)]:
                with self.subTest(case=label):
                    run = subprocess.run([str(EXE), mode, str(target)], capture_output=True, text=True,
                                         timeout=10, creationflags=subprocess.CREATE_NO_WINDOW)
                    self.assertEqual(run.returncode, 0, run.stdout+run.stderr)
                    if label == 'limit':
                        raw = json.loads(target.read_text())
                        self.assertEqual(raw['attempts'], 4)
                        self.assertEqual(len(raw['samples']), 4)
                        self.assertTrue(raw['limit_reached'])
                    elif label == 'no-overwrite':
                        self.assertEqual(normal.read_bytes(), before)
                    else:
                        self.assertFalse(target.exists())
            invalid = json.loads(before)
            invalid['samples'][0]['ticks'] = invalid['begin']-1
            bad = root/'malformed.json'; bad.write_text(json.dumps(invalid))
            with self.assertRaisesRegex(ValueError, 'clock'):
                cpu.analyze(bad, EXE, expected_exe, expected_pdb)


if __name__ == '__main__':
    unittest.main()
