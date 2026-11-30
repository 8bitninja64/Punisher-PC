import contextlib
import difflib
import importlib.util
import io
from pathlib import Path
import subprocess
import tempfile
import unittest

spec = importlib.util.spec_from_file_location('patches', Path(__file__).resolve().parents[1] / 'scripts/apply_framework_patches.py')
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class PatchStackTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.sdk = self.root / 'sdk'; self.sdk.mkdir()
        self.patches = self.root / 'patches'; self.patches.mkdir()
        module.git(self.sdk, 'init', '-q')
        self.versions = ['one\ntwo\nthree\nfour\n', 'ONE\ntwo\nthree\nfour\n', 'ONE\nTWO\nthree\nfour\n']
        (self.sdk / 'sample.txt').write_bytes(self.versions[0].encode())
        module.git(self.sdk, 'add', 'sample.txt')
        module.git(self.sdk, '-c', 'user.name=Test Fixture', '-c', 'user.email=fixture@invalid', 'commit', '-qm', 'fixture')
        self.pin = module.git(self.sdk, 'rev-parse', 'HEAD').stdout.decode().strip()
        for n in range(2):
            patch = ''.join(difflib.unified_diff(self.versions[n].splitlines(True), self.versions[n+1].splitlines(True), fromfile='a/sample.txt', tofile='b/sample.txt'))
            (self.patches / f'{n}.patch').write_bytes(patch.encode())

    def apply(self, pin=None):
        with contextlib.redirect_stdout(io.StringIO()):
            module.apply_stack(self.sdk, self.patches, pin or self.pin)

    def test_fresh_and_overlapping_repeat(self):
        self.apply(); self.apply()
        self.assertEqual((self.sdk/'sample.txt').read_text(), self.versions[2])

    def test_partial_prefix_and_crlf(self):
        (self.sdk/'sample.txt').write_bytes(self.versions[1].replace('\n','\r\n').encode())
        self.apply()
        self.assertEqual((self.sdk/'sample.txt').read_text(), self.versions[2])

    def test_unrecognized_edits_preserved(self):
        (self.sdk/'sample.txt').write_text('local change\n')
        with self.assertRaisesRegex(ValueError, 'local edits preserved'): self.apply()
        self.assertEqual((self.sdk/'sample.txt').read_text(), 'local change\n')

    def test_pin_mismatch_preserves_tree(self):
        with self.assertRaisesRegex(ValueError, 'revision differs'): self.apply('incorrect')
        self.assertEqual((self.sdk/'sample.txt').read_text(), self.versions[0])


if __name__ == '__main__': unittest.main()
