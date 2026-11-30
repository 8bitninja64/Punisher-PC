"""The generator's manual scan (--exclude-manual src/probe_audio_capture.c) must
see the game hooks both hosts share through src/patches/shared_hooks.inc
(framework patch manual-scan-includes). Without it a fresh generation emits
sub_002921A6 itself and no sub_00194970 entry hook, and the build fails to link
on both platforms."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'external/xboxrecomp/tools'))


class SharedHooksScan(unittest.TestCase):
    def test_shared_hooks_are_manual(self):
        from recomp import manual_scan
        manual = str(ROOT / 'src/probe_audio_capture.c')
        skip, wrap, _ = manual_scan.scan(manual)
        self.assertIn(0x002921A6, skip)      # native matmul wraps the generated body
        self.assertIn(0x002921A6, wrap)
        self.assertIn(0x00194970, manual_scan.entry_hooks(manual))  # unlock_all hook
        self.assertIn('sub_002921A6', manual_scan.definition_names(manual))


if __name__ == '__main__':
    unittest.main()
