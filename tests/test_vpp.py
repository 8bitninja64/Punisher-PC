import importlib.util
from pathlib import Path
import struct
import unittest
import zlib

spec = importlib.util.spec_from_file_location('vpp', Path(__file__).resolve().parents[1] / 'tools/vpp_inspect.py')
vpp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(vpp)

class VppTests(unittest.TestCase):
    def fixture(self, name=b'test.tbl', length=3):
        data = bytearray(6144)
        struct.pack_into('<5I', data, 0, 0x51890ACE, 3, 1, len(data), 2048)
        data[2048:2048+len(name)] = name
        struct.pack_into('<II', data, 2072, length, length)
        data[4096:4099] = b'abc'
        return data

    def test_payload_alignment(self):
        result = vpp.parse(self.fixture())
        self.assertEqual(result['entries'][0]['offset'], 4096)
        self.assertEqual(result['entries'][0]['sha256'], 'ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad')

    def test_reject_path_escape(self):
        with self.assertRaises(ValueError):
            vpp.parse(self.fixture(b'../outside'))

    def test_reject_out_of_bounds(self):
        with self.assertRaises(ValueError):
            vpp.parse(self.fixture(length=8192))

    def test_reject_unknown_compression(self):
        data = self.fixture()
        struct.pack_into('<I', data, 2076, 2)
        with self.assertRaises(ValueError):
            vpp.parse(data)

    def test_verified_alignments_keep_directory_sectors(self):
        for boundary in (64, 2048, 4096):
            with self.subTest(boundary=boundary):
                data = bytearray(12288)
                struct.pack_into('<5I',data,0,0x51890ACE,3,2,len(data),boundary)
                for i, name in enumerate((b'one.bin', b'two.bin')):
                    data[2048+i*32:2048+i*32+len(name)] = name
                    struct.pack_into('<II',data,2048+i*32+24,3,3)
                data[4096:4099] = b'abc'
                second = 4096 + boundary
                data[second:second+3] = b'def'
                result = vpp.parse(data)
                self.assertEqual(result['entries'][1]['offset'], second)
                self.assertEqual(vpp.read_entry(data,result['entries'][1]), b'def')

    def compressed(self, payload=b'a'*3000):
        data = self.fixture(length=len(payload))
        stored = zlib.compress(payload)
        struct.pack_into('<I',data,2076,len(stored))
        data[4096:4096+len(stored)] = stored
        return data, stored

    def test_complete_compressed_member(self):
        data, stored = self.compressed()
        entry = vpp.parse(data)['entries'][0]
        self.assertTrue(entry['compressed'])
        self.assertEqual(entry['stored_size'],len(stored))
        self.assertEqual(vpp.read_entry(data,entry),b'a'*3000)

    def test_compressed_corruption_and_shape_rejected(self):
        for kind in ('checksum','truncated','trailing','short_output','long_output','bound'):
            with self.subTest(kind=kind):
                data, stored = self.compressed()
                if kind=='checksum': data[4096+len(stored)-1] ^= 1
                elif kind=='truncated': struct.pack_into('<I',data,2076,len(stored)-1)
                elif kind=='trailing': struct.pack_into('<I',data,2076,len(stored)+1)
                elif kind=='short_output': struct.pack_into('<I',data,2072,3001)
                elif kind=='long_output': struct.pack_into('<I',data,2072,2999)
                else: struct.pack_into('<I',data,2072,0xFFFFFFFF)
                with self.assertRaises(ValueError): vpp.parse(data)

    def test_unknown_alignment_and_unsafe_names(self):
        data=self.fixture();struct.pack_into('<I',data,16,128)
        with self.assertRaises(ValueError): vpp.parse(data)
        for name in (b'CON',b'NUL.bin',b'bad\x01.tbl',b'bad.',b'x'*24):
            with self.subTest(name=name),self.assertRaises(ValueError):
                vpp.parse(self.fixture(name))

    def test_duplicate_case_names_and_directory_overflow(self):
        data=self.fixture();struct.pack_into('<I',data,8,2)
        data[2080:2112]=data[2048:2080];data[2080:2084]=b'TEST'
        with self.assertRaisesRegex(ValueError,'duplicate'): vpp.parse(data)
        # A read-only ordered inventory can retain duplicates without extracting.
        data.extend(bytes(2048));struct.pack_into('<I',data,12,len(data))
        data[6144:6147]=b'def'
        indexed=vpp.index(data,allow_duplicates=True)
        self.assertEqual([e['index'] for e in indexed['entries']],[0,1])
        struct.pack_into('<I',data,8,0xFFFFFFFF)
        with self.assertRaisesRegex(ValueError,'directory'): vpp.parse(data)

if __name__ == '__main__':
    unittest.main()
