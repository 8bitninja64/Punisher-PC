"""Reject damaged saves and preserve every payload byte during copy migration."""
import hmac
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'scripts'))
from prepare_xemu_checkpoint import resign_native_profile


class MigrationTests(unittest.TestCase):
    def setUp(self):
        self.payload = bytes((i*71+(i>>8)) & 255 for i in range(29932))
        self.native = self.payload+hmac.digest(bytes(16), self.payload, 'sha1')
        self.key = bytes(range(16))

    def test_only_signature_changes_and_source_stays_identical(self):
        source_copy = bytes(self.native)
        result = resign_native_profile(self.native, self.key)
        self.assertEqual(self.native, source_copy)
        self.assertEqual(len(result), len(self.native))
        self.assertEqual(result[:-20], self.payload)
        self.assertNotEqual(result[-20:], self.native[-20:])
        self.assertTrue(hmac.compare_digest(result[-20:], hmac.digest(self.key, result[:-20], 'sha1')))
        self.assertFalse(hmac.compare_digest(result[-20:], hmac.digest(bytes(16), result[:-20], 'sha1')))

    def test_corrupt_payload_or_signature_rejected(self):
        for index in (0, 16384, 29931, 29932, 29951):
            value = bytearray(self.native)
            value[index] ^= 1
            with self.subTest(index=index), self.assertRaises(ValueError):
                resign_native_profile(bytes(value), self.key)

    def test_wrong_shape_and_accidental_repeat_rejected(self):
        for data, key in ((self.native[:-1], self.key), (self.native+b'\0', self.key),
                          (self.native, bytes(16)), (self.native, bytes(15)),
                          (self.native, bytes(17)), (resign_native_profile(self.native, self.key), self.key)):
            with self.subTest(size=len(data), key_size=len(key)), self.assertRaises(ValueError):
                resign_native_profile(data, key)


if __name__ == '__main__':
    unittest.main()
