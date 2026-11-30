import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location('geometry_analysis', Path(__file__).resolve().parents[1]/'scripts/analyze_geometry_trace.py')
analysis = importlib.util.module_from_spec(spec)
spec.loader.exec_module(analysis)


class GeometryPolicyTests(unittest.TestCase):
    def rows(self):
        result = []
        for i in range(4096):
            vertex_hash = str(i % 2)*64
            identity = (256, 512, 12, vertex_hash, 'f'*64)
            result.append(dict(stride=256, vertex_bytes=512, index_bytes=12,
                identity=identity, vertex_sha256=vertex_hash, index_sha256='f'*64,
                legacy_key='0'*16, wide_key=str(i % 2)*16))
        return result

    def test_collision_never_counts_as_reuse(self):
        r = analysis.replay(self.rows(), 'legacy_key', 4096, 8)['counters']
        self.assertEqual((r['hits'], r['misses'], r['collisions']), (0, 4096, 4095))
        self.assertEqual(r['total_upload_bytes'], 4096*524)

    def test_two_stable_resources_admitted_once(self):
        r = analysis.replay(self.rows(), 'wide_key', 4096, 8)
        self.assertEqual((r['counters']['hits'], r['counters']['creations']), (4094, 2))
        self.assertEqual(r['counters']['total_upload_bytes'], 4*524)
        self.assertEqual(r['after_1024_warmup']['total_upload_bytes'], 0)

    def test_entry_and_byte_pressure_force_misses(self):
        for byte_limit, entries in ((4096, 1), (1024, 8), (100, 8)):
            r = analysis.replay(self.rows(), 'wide_key', byte_limit, entries)['counters']
            self.assertEqual(r['hits'], 0)
            self.assertEqual(r['total_upload_bytes'], 4096*524)

    def test_full_signature_is_an_upper_bound(self):
        rows = self.rows()
        for row in rows:
            row['wide_key'] = 'a'*16
        r = analysis.replay(rows, 'full_signature', 4096, 8)['counters']
        self.assertEqual(r['hits'], 4094)
        self.assertEqual(r['collisions'], 0)


if __name__ == '__main__':
    unittest.main()
