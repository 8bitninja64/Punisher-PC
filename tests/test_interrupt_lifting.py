import sys
import unittest
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'external/xboxrecomp'))
from tools.recomp.test_flag_join_backedge import _translate

class InterruptLifting(unittest.TestCase):
    def test_interrupt_mask_and_saved_flags(self):
        code = _translate(bytes.fromhex('9cfa9c589dfbc3'))
        self.assertIn('xbox_CpuSetInterruptFlag(0)', code)
        self.assertIn('xbox_CpuSetInterruptFlag(1)', code)
        self.assertIn('recomp_popfd(_efl)', code)
        self.assertNotIn('RECOMP_UNIMPL', code)

if __name__ == '__main__':
    unittest.main()
