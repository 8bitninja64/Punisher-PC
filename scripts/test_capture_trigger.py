"""Regression for a real Windows trigger lock and session error reporting."""
import ctypes as C
from ctypes import wintypes as W
import json
from pathlib import Path
import runpy
import sys
import tempfile
import types
import unittest
from unittest.mock import Mock, patch

from capture_trigger import release_trigger

TEST_ROOT=Path(__file__).resolve().parents[1]/'private/test_evidence/capture_trigger_tests'
TEST_ROOT.mkdir(exist_ok=True)

class TriggerTests(unittest.TestCase):
    def test_real_windows_sharing_violation_then_release(self):
        api=C.WinDLL('kernel32',use_last_error=True)
        api.CreateFileW.argtypes=[W.LPCWSTR,W.DWORD,W.DWORD,C.c_void_p,W.DWORD,W.DWORD,W.HANDLE]
        api.CreateFileW.restype=W.HANDLE
        api.CloseHandle.argtypes=[W.HANDLE]
        with tempfile.TemporaryDirectory(dir=TEST_ROOT) as folder:
            path=Path(folder)/'trigger';path.touch()
            handle=api.CreateFileW(str(path),0x80000000,3,None,3,0,None)
            self.assertNotEqual(handle,C.c_void_p(-1).value)
            try:
                self.assertFalse(release_trigger(path))
                self.assertTrue(path.exists())
            finally:api.CloseHandle(handle)
            self.assertTrue(release_trigger(path))
            self.assertFalse(path.exists())
            self.assertTrue(release_trigger(path))

    def test_only_sharing_errors_are_retried(self):
        for code in (32,33,5):
            error=OSError('fixture');error.winerror=code
            path=Mock();path.unlink.side_effect=error
            if code in (32,33):self.assertFalse(release_trigger(path))
            else:
                with self.assertRaises(OSError):release_trigger(path)

    def session_failure(self, release, seconds=120, expect_timeout=False):
        with tempfile.TemporaryDirectory(dir=TEST_ROOT) as folder:
            root=Path(folder);(root/'private/test_evidence').mkdir(parents=True)
            fixture=root/'fixture';fixture.mkdir();fixture.with_suffix('.json').write_text('{}')
            reference=root/'reference.json';reference.write_text(json.dumps(dict(executable_path=str(root/'fake.exe'),executable_sha256='fixture',environment={'RECOMP_PAD_SCRIPT':'80000:start:500'})))
            benchmark=types.ModuleType('benchmark_checkpoint')
            benchmark.ROOT=root;benchmark.FIXTURE=fixture
            benchmark.inventory=lambda p:{};benchmark.digest=lambda p:'fixture'
            play=types.ModuleType('play_native');play.preserve_failed_build=Mock(return_value={'fixture':True})
            child=Mock();child.poll.return_value=None;child.wait.return_value=-9
            child.kill.side_effect=lambda:setattr(child.poll,'return_value',-9)
            child.pid=123
            frame=Mock();frame.name='scene00001.bmp';frame.stat.return_value=types.SimpleNamespace(st_mtime_ns=10**30,st_size=921654)
            clock=iter([0]+list(range(81,seconds+100)))
            script=Path(__file__).with_name('checkpoint_session.py')
            with patch.dict(sys.modules,{'benchmark_checkpoint':benchmark,'play_native':play}), \
                 patch.object(sys,'argv',[str(script),'--name','fixture','--reference-manifest',str(reference),'--seconds',str(seconds)]+(['--capture-interval','10','--capture-limit','180'] if expect_timeout else [])), \
                 patch('subprocess.Popen',return_value=child),patch('time.monotonic',side_effect=lambda:next(clock)), \
                 patch('time.sleep'),patch.object(Path,'glob',lambda p,pattern:[frame] if pattern=='scene*.bmp' else []), \
                 patch('capture_trigger.release_trigger',side_effect=release) as releases:
                with self.assertRaises(SystemExit) as result:runpy.run_path(str(script),run_name='__main__')
            self.assertEqual(result.exception.code,1)
            report=json.loads((root/'private/test_evidence/fixture/report.json').read_text())
            if expect_timeout:
                self.assertNotIn('orchestration_error',report)
                self.assertEqual(report['forced_stop_reason'],'outer_timeout')
                self.assertTrue(report['outer_timeout'])
                self.assertEqual(report['settings']['RECOMP_WATCHDOG_SECS'],str(seconds))
                self.assertGreaterEqual(report['elapsed_seconds'],seconds+5)
                self.assertLess(report['elapsed_seconds'],seconds+10)
                self.assertEqual(report['capture_interval_seconds'],10)
                self.assertEqual(report['capture_cycle_limit'],180)
                self.assertGreater(releases.call_count,60)
                self.assertLessEqual(releases.call_count,180)
            else:
                self.assertIn('orchestration_error',report)
                self.assertEqual(report['forced_stop_reason'],'orchestration_error')
                self.assertFalse(report['outer_timeout'])
            child.kill.assert_called_once();play.preserve_failed_build.assert_called_once()
            return report

    def test_unexpected_error_still_reports_and_preserves(self):
        error=OSError('access denied fixture');error.winerror=5
        self.assertIn('access denied fixture',self.session_failure(error)['orchestration_error'])

    def test_persistent_lock_has_deadline_and_report(self):
        self.assertIn('two seconds',self.session_failure(lambda p:False)['orchestration_error'])

    def test_long_session_retains_outer_deadline_and_failure_preservation(self):
        self.session_failure(lambda p:True,seconds=1800,expect_timeout=True)


if __name__=='__main__':unittest.main()
