import hashlib
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'scripts'))
from pfb_service import pfb_service_capability, service_report
from play_native import play_environment


class PfbServiceEvidence(unittest.TestCase):
    def test_selection_does_not_inherit_service_or_audit(self):
        source={'PUNISHER_PFB_SERVICE':'1','PUNISHER_PFB_SERVICE_AUDIT':'1'}
        self.assertNotIn('PUNISHER_PFB_SERVICE',play_environment(source,Path('saves'),1))
        selected=play_environment(source,Path('saves'),1,pfb_service=True)
        self.assertEqual(selected['PUNISHER_PFB_SERVICE'],'1')
        self.assertNotIn('PUNISHER_PFB_SERVICE_AUDIT',selected)

    def test_receipt_requires_patch_and_each_compiled_input(self):
        with tempfile.TemporaryDirectory() as folder:
            root=Path(folder);patch=root/'patches/xboxrecomp/z-pfb-service.patch'
            patch.parent.mkdir(parents=True);patch.write_bytes(b'patch')
            files=['src/pfb_service/worker.h','src/pfb_service/service_gate.h',
                   'src/probe_audio_capture.c','src/renderer/frame_benchmark.h','src/probe_pfb_capture.inc','src/probe_pfb_capture.h','src/probe_graphics.c']
            hashes={}
            for name in files:
                p=root/name;p.parent.mkdir(parents=True,exist_ok=True);p.write_bytes(name.encode())
                hashes[name]=hashlib.sha256(p.read_bytes()).hexdigest()
            receipt={'source_sha256':hashes,'framework_patch_hashes':{patch.name:hashlib.sha256(patch.read_bytes()).hexdigest()}}
            self.assertTrue(pfb_service_capability(receipt,root))
            self.assertFalse(pfb_service_capability({},root))
            for name in files:
                p=root/name;data=p.read_bytes();p.write_bytes(b'changed')
                self.assertFalse(pfb_service_capability(receipt,root),name);p.write_bytes(data)
            patch.write_bytes(b'changed');self.assertFalse(pfb_service_capability(receipt,root))

    def test_missing_duplicate_inactive_and_inconsistent_counts_fail(self):
        for text in ['', '[PFB SERVICE] wakes=10 clears=0 expired=10',
                     '[PFB SERVICE] wakes=10 clears=9 expired=2',
                     '[PFB SERVICE] wakes=10 clears=9 expired=1\n'*2]:
            with self.subTest(text=text),self.assertRaises(ValueError):service_report(text)

    def test_joined_report_and_interrupted_pending_wake(self):
        self.assertEqual(service_report('[PFB SERVICE] wakes=10 clears=9 expired=1')['clears'],9)
        self.assertEqual(service_report('[PFB SERVICE] wakes=10 clears=8 expired=1')['wakes'],10)


if __name__=='__main__':unittest.main()
