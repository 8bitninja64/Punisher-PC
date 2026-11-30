"""Synthetic x86 entries must not truncate a different instruction stream."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'external/xboxrecomp'))
from tools.disasm.engine import DisasmEngine
from tools.disasm.functions import FunctionDetector
from tools.disasm.labels import LabelManager
from tools.disasm.loader import BinaryImage, SectionInfo


def detect(code, entries):
    base=0x10000
    section=SectionInfo('.text',base,len(code),0,len(code),False,True,'')
    image=BinaryImage('synthetic',code,base,len(code),base,0,[section])
    engine=DisasmEngine(image);engine.linear_sweep(section)
    detector=FunctionDetector(engine,image,None,LabelManager())
    for offset in entries:
        engine.decode_at(base+offset)
        detector._add_candidate(base+offset,1.0,'known')
    detector._build_functions([section])
    return detector,engine


class FunctionBoundaryTests(unittest.TestCase):
    def test_interior_halt_byte_does_not_drop_real_epilogue(self):
        # push ebp; mov ebp,esp; mov [ebp-12],al; xor eax,eax; leave; ret 4
        # The displacement F4 also decodes as HLT from a false second entry.
        code=bytes.fromhex('55 8bec 8845f4 33c0 c9 c20400')
        d,e=detect(code,[0,5])
        self.assertEqual(e.instructions[0x10005].mnemonic,'hlt')
        self.assertEqual(d.functions[0x10000].end,0x10000+len(code))
        self.assertIn(0x10005,d.functions) # overlapping entries remain supported

    def test_multiple_interior_entries_keep_later_aligned_boundary(self):
        # A MOV immediate contains NOP,NOP,RET. Both alternate streams are
        # meaningful entries; neither may cut the original MOV/ADD/RET body.
        code=bytes.fromhex('b8 9090c390 83c001 c3 33c0 c3')
        d,_=detect(code,[0,1,2,9])
        self.assertEqual(d.functions[0x10000].end,0x10009)
        self.assertEqual(d.functions[0x10009].end,0x1000c)
        self.assertIn(0x10001,d.functions);self.assertIn(0x10002,d.functions)

    def test_aligned_entry_still_bounds_fallthrough(self):
        code=bytes.fromhex('b801000000 40 c3')
        d,_=detect(code,[0,5])
        self.assertEqual(d.functions[0x10000].end,0x10005)
        self.assertEqual(d.functions[0x10005].end,0x10007)

    def test_terminal_before_next_candidate_still_stops(self):
        code=bytes.fromhex('33c0 c3 90 b802000000 c3')
        d,_=detect(code,[0,4])
        self.assertEqual(d.functions[0x10000].end,0x10003)
        self.assertEqual(d.functions[0x10004].end,0x1000a)


if __name__=='__main__':unittest.main()
