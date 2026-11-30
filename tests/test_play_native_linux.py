"""Linux launcher: the game-side defaults equal the Windows launcher's values
and honour the same rollback flags (scripts/play_native_linux.py game_defaults).
Runs on Linux (the launcher imports fcntl)."""
import argparse
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))


@unittest.skipUnless(sys.platform.startswith('linux'), 'Linux launcher')
class GameDefaults(unittest.TestCase):
    def args(self, **flags):
        names = ('aspect_4x3', 'guest_vsync', 'guest_vsync_off', 'no_runpb_guard', 'no_draw_merge',
                 'decode_reference', 'serial_pfb')
        return argparse.Namespace(**{n: flags.get(n, False) for n in names})

    def test_defaults_match_windows_values(self):
        import play_native, play_native_linux
        env = play_native_linux.game_defaults(self.args())
        for key, value in play_native.RUNPB_RETURN_ENV.items():
            self.assertEqual(env[key], value)
        self.assertEqual(env['PUNISHER_GUEST_VSYNC'], '0')
        self.assertEqual(env['PUNISHER_WIDESCREEN'], '1')
        self.assertEqual(env['RECOMP_DISPLAY_ASPECT'], '16:9')
        self.assertEqual(env['PUNISHER_PFB_SERVICE'], '1')
        self.assertEqual(env['PUNISHER_DECODE_FAST'], '2')
        self.assertEqual(env['RECOMP_DRAW_MERGE'], '1')

    def test_rollbacks(self):
        import play_native_linux
        env = play_native_linux.game_defaults(self.args(aspect_4x3=True, guest_vsync=True, no_draw_merge=True,
                                                         decode_reference=True, serial_pfb=True))
        for key in ('PUNISHER_WIDESCREEN', 'RECOMP_DISPLAY_ASPECT', 'PUNISHER_GUEST_VSYNC', 'RECOMP_DRAW_MERGE',
                    'PUNISHER_DECODE_FAST', 'PUNISHER_PFB_SERVICE'):
            self.assertNotIn(key, env)
        self.assertEqual(env['RECOMP_PB_RUNPB_RETURN'], '1')   # the guard stays in every mode
        env = play_native_linux.game_defaults(self.args(no_runpb_guard=True))
        self.assertNotIn('RECOMP_PB_RUNPB_RETURN', env)
        self.assertNotIn('PUNISHER_GUEST_VSYNC', env)            # vsync off needs the guard
        with self.assertRaises(ValueError):
            play_native_linux.game_defaults(self.args(no_runpb_guard=True, guest_vsync_off=True))


if __name__ == '__main__':
    unittest.main()
