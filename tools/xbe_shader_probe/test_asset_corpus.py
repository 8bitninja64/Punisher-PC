"""Check the asset-corpus CLI with project-authored MOV microcode only."""
from pathlib import Path
import argparse
import struct
import subprocess
import tempfile
import unittest

MOV = (0, (1 << 21) | 0x1B, 2 << 26, (15 << 12) | (1 << 11) | 1)
VALID = struct.pack('<5I', 0x12078, *MOV)


class AssetCorpusTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        self.input = self.root/'synthetic.xvu'
        self.input.write_bytes(VALID)

    def run_probe(self, output, *inputs):
        return subprocess.run([str(PROBE), str(output), *map(str, inputs)],
                              capture_output=True, text=True, timeout=10)

    def test_exact_mov_records_and_reproducibility(self):
        for name in ('first', 'second'):
            result = self.run_probe(self.root/name, self.input)
            self.assertEqual(result.returncode, 0, result.stderr)
            records = sorted((self.root/name).glob('vertex*.bin'))
            self.assertEqual(len(records), 64)
            for record in records:
                data = record.read_bytes()
                self.assertEqual(len(data), 5648)
                self.assertEqual(struct.unpack_from('<4I', data), (0x56534332, 0, 0, 1))
                self.assertEqual(data[16:32], VALID[4:])
                self.assertEqual(data[32:2192], bytes(2160))
                self.assertEqual(data[5264:5280], data[5520:5536])  # input v0 == oPos
                if name == 'second':
                    self.assertEqual(data, (self.root/'first'/record.name).read_bytes())

    def test_invalid_files_create_no_output(self):
        bad = {
            'short': VALID[:-1], 'trailing': VALID+b'\0',
            'state': struct.pack('<I', 0x17378)+VALID[4:],
            'count': struct.pack('<I', 0x22078)+VALID[4:],
            'no_end': VALID[:-4]+struct.pack('<I', MOV[3] & ~1),
            'early_end': struct.pack('<I', 0x22078)+VALID[4:]+VALID[4:],
        }
        for name, payload in bad.items():
            with self.subTest(name=name):
                self.input.write_bytes(payload)
                output = self.root/name
                result = self.run_probe(output, self.input)
                self.assertEqual(result.returncode, 2)
                self.assertIn('Invalid vertex asset', result.stderr)
                self.assertFalse(output.exists())

    def test_all_inputs_validated_before_output(self):
        invalid = self.root/'invalid.xvu'
        invalid.write_bytes(b'bad')
        output = self.root/'output'
        result = self.run_probe(output, self.input, invalid)
        self.assertEqual(result.returncode, 2)
        self.assertFalse(output.exists())

    def test_existing_output_preserved(self):
        output = self.root/'output'
        output.mkdir()
        marker = output/'keep.bin'
        marker.write_bytes(b'preserve exactly')
        result = self.run_probe(output, self.input)
        self.assertEqual(result.returncode, 2)
        self.assertIn('Refusing to overwrite', result.stderr)
        self.assertEqual(list(output.iterdir()), [marker])
        self.assertEqual(marker.read_bytes(), b'preserve exactly')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('probe', type=Path)
    PROBE = parser.parse_args().probe.resolve(strict=True)
    unittest.main(argv=['test_asset_corpus'], verbosity=2)
