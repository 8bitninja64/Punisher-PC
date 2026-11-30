from pathlib import Path
import struct
import sys
import tempfile
import unittest

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
from inventory_game_resources import texture_metadata, pixel_metadata, inventory


class ResourceInventoryTests(unittest.TestCase):
    def texture(self):
        data=bytearray(4352)
        struct.pack_into('<8I',data,0,0x564B4547,8,48,256,1,0,1,128)
        struct.pack_into('<IHH',data,32,4096,16,16)
        data[40]=12;data[43]=1;data[45]=1
        data[48:52]=b'one\0'
        return data

    def test_texture_metadata_uses_original_format_translation(self):
        for source,expected in [(6,0x12),(10,6),(11,2),(12,0xB),(20,0xB),(255,None)]:
            data=self.texture();data[40]=source
            row=texture_metadata(data)['textures'][0]
            self.assertEqual((row['gpu_format'],row['width'],row['height'],row['frames'],row['mip_levels']),
                             (expected,16,16,1,1))

    def test_texture_unknown_version_and_bounds_fail(self):
        for at,value in [(4,7),(8,96),(12,255),(16,0xFFFFFFFF),(32,31),(32,4352)]:
            with self.subTest(at=at,value=value):
                data=self.texture();struct.pack_into('<I',data,at,value)
                with self.assertRaises(ValueError): texture_metadata(data)
        data=self.texture();data[48:80]=b'a'*32
        with self.assertRaises(ValueError): texture_metadata(data)

    def test_shader_reports_bump_support_but_not_luminance(self):
        data=bytearray(244);data[:4]=b'PSB0'
        struct.pack_into('<I',data,4+53*4,4)
        struct.pack_into('<I',data,4+54*4,1|(1<<5)|(6<<10))
        struct.pack_into('<I',data,4+56*4,1<<16)
        result=pixel_metadata(data)
        self.assertEqual(result['texture_modes'],[1,1,6,0])
        self.assertEqual(result['unsupported_texture_modes'],[])
        self.assertEqual(result['other_stage_input'],1<<16)
        struct.pack_into('<I',data,4+54*4,1|(1<<5)|(7<<10))
        self.assertEqual(pixel_metadata(data)['unsupported_texture_modes'],[7])
        with self.assertRaises(ValueError): pixel_metadata(data[:-1])
        data[0]=0
        with self.assertRaises(ValueError): pixel_metadata(data)

    def test_empty_and_failed_archives_do_not_claim_members(self):
        with tempfile.TemporaryDirectory() as directory:
            root=Path(directory)
            self.assertTrue(inventory(root)['errors'])
            good=bytearray(6144)
            struct.pack_into('<5I',good,0,0x51890ACE,3,1,len(good),2048)
            good[2048:2053]=b'a.tbl';struct.pack_into('<II',good,2072,3,3)
            good[4096:4099]=b'abc';(root/'good.vpp').write_bytes(good)
            bad=bytearray(good)+bytearray(2048)
            struct.pack_into('<II',bad,8,2,len(bad));bad[2080:2085]=b'b.tbl'
            struct.pack_into('<II',bad,2104,3,2);bad[6144:6146]=b'xx'
            (root/'bad.vpp').write_bytes(bad)
            result=inventory(root)
            self.assertEqual(len(result['errors']),1)
            self.assertEqual(result['summary']['entries'],1)
            self.assertEqual(result['summary']['extensions'],{'.tbl':1})


if __name__=='__main__': unittest.main()
