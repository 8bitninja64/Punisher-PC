import json
from pathlib import Path
import sys,tempfile,unittest
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
from benchmark_checkpoint import digest
from gp_backend import default_gp_backend,gp_backend_settings
from stage_gp_backend import stage_backend


def fixture(folder):
    dll=folder/'source.dll';dll.write_bytes(b'synthetic identity fixture; never loaded')
    dll.with_suffix('.dll.build.json').write_text(json.dumps(dict(exit_code=0,dll_sha256=digest(dll),donor_commit='aa54c34cae1c09410d74c69a44210a9867fe2d16',archive_sha256='ff031c6daf89f4c2c78a5943920bf483b044e8ec805feaf1efe32c80f991b09c')))
    return dll


class Staging(unittest.TestCase):
    def test_verified_default_and_idempotent_stage(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp);dll=fixture(root);target=stage_backend(dll,root)
            self.assertEqual(default_gp_backend(root),target)
            self.assertEqual(digest(dll),digest(target))
            before=target.stat().st_mtime_ns
            self.assertEqual(stage_backend(dll,root),target)
            self.assertEqual(target.stat().st_mtime_ns,before)
            self.assertEqual(gp_backend_settings(target)['PUNISHER_GP_DSP'],'1')
            target.write_bytes(b'corrupt')
            with self.assertRaises(ValueError):default_gp_backend(root)

    def test_missing_default_never_silently_bypasses(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp)
            with self.assertRaisesRegex(FileNotFoundError,'stage_gp_backend'):default_gp_backend(root)
            self.assertFalse((root/'build').exists())

    def test_damaged_source_creates_nothing(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp);dll=fixture(root);dll.write_bytes(b'corrupt')
            with self.assertRaises(ValueError):stage_backend(dll,root)
            self.assertFalse((root/'build').exists())

    def test_existing_different_install_is_preserved(self):
        with tempfile.TemporaryDirectory() as temp:
            root=Path(temp);dll=fixture(root);target=root/'build/native/audio/punisher_gp_jit.dll'
            target.parent.mkdir(parents=True);target.write_bytes(b'existing unknown build')
            with self.assertRaises(ValueError):stage_backend(dll,root)
            self.assertEqual(target.read_bytes(),b'existing unknown build')
            self.assertFalse(target.with_suffix('.dll.build.json').exists())

if __name__=='__main__':unittest.main()
