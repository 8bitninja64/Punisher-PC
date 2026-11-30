"""Synthetic x86: two ADD edges meet at a sign-flag loop condition."""
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'external/xboxrecomp'))
from tools.recomp.test_flag_join_backedge import _translate

class SignJoinRegression(unittest.TestCase):
    def test_sign_condition_is_not_constant_false_at_add_join(self):
        # add edx,0; loop: jns done; add edx,ebx; jmp loop; done: ret
        code = _translate(bytes.fromhex('83c200790401daebfac3'))
        self.assertNotIn('if (_flags /* jns', code)
        self.assertIn('_jf_00010003', code)
        self.assertEqual(code.count('_jf_00010003 = ((_fas >= 0)) ? 1 : 0;'), 2)

if __name__ == '__main__':
    unittest.main()
