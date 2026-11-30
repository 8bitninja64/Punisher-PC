"""Controller injection boundaries; original read-only transport remains strict."""
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'scripts'))
from probe_xemu_controller import input_bytes, write_input


class ControllerMemory:
    def __init__(self, data, corrupt=False):
        self.data = data
        self.calls = []
        self.corrupt = corrupt

    def read(self, address, length):
        self.calls.append(('read', address, length))
        return self.data

    def _exchange(self, command):
        self.calls.append(command)
        header, payload = command.split(':')
        assert header == 'M100000,e'
        self.data = bytes.fromhex(payload)+self.data[14:]
        if self.corrupt:
            self.data = self.data[:21]+bytes([self.data[21]^1])
        return 'OK'


class InputTests(unittest.TestCase):
    def test_press_release_layout_and_axes(self):
        original = bytes(range(22))
        start = input_bytes(original, 'start', 0xffffffff)
        self.assertEqual(start[:6], struct.pack('<IH', 0xffffffff, 0x10))
        self.assertEqual(start[6:14], bytes(8))
        self.assertEqual(start[14:], original[14:])
        self.assertEqual(input_bytes(original, 'a', 0)[6:14], b'\xff'+bytes(7))
        self.assertEqual(input_bytes(original, 'none', 0)[4:14], bytes(10))

    def test_exact_bounded_write_and_readback(self):
        original = bytes(range(22))
        memory = ControllerMemory(original)
        value = write_input(memory, 0x100000, original, 'start', 5, 0x100000-0x34)
        self.assertEqual(value, memory.data)
        self.assertEqual(len([c for c in memory.calls if isinstance(c, str)]), 1)
        self.assertEqual(value[14:], original[14:])

    def test_invalid_input_never_writes(self):
        for address, original, button, packet in (
            (0x80010000,bytes(22),'start',1), (0x100001,bytes(22),'start',1),
            (0x100000,bytes(21),'start',1), (0x100000,bytes(22),'quit',1),
            (0x100000,bytes(22),'start',0x100000000)):
            with self.subTest(address=address, button=button, size=len(original)):
                memory = ControllerMemory(original)
                with self.assertRaises(ValueError):
                    write_input(memory, address, original, button, packet, 0x100000-0x34)
                self.assertFalse(memory.calls)

    def test_changed_input_and_corrupt_readback_detected(self):
        memory = ControllerMemory(bytes(22))
        with self.assertRaises(ValueError):
            write_input(memory, 0x100000, bytes(range(22)), 'start', 1, 0x100000-0x34)
        self.assertFalse(any(isinstance(c,str) for c in memory.calls))
        memory = ControllerMemory(bytes(22), corrupt=True)
        with self.assertRaises(RuntimeError):
            write_input(memory, 0x100000, bytes(22), 'start', 1, 0x100000-0x34)


if __name__ == '__main__':
    unittest.main()
