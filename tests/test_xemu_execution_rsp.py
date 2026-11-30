"""Execution driver permits debugger controls, never guest writes."""
from pathlib import Path
import sys
import time
import unittest
import struct
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'scripts'))
from capture_xemu_audio import ExecutionRSP, capture_processors

class SocketFixture:
    def __init__(self, reply):
        self.data = bytearray(b'+$'+reply+b'#'+f'{sum(reply)&255:02x}'.encode())
        self.sent = bytearray()
    def recv(self, count):
        value = bytes(self.data[:count]); del self.data[:count]
        return value
    def sendall(self, data):
        self.sent.extend(data)

class ExecutionTests(unittest.TestCase):
    def test_hardware_breakpoint_step_continue_detach(self):
        for command in ('Z1,29b351,1','z1,29b351,1','s','c','D'):
            with self.subTest(command=command):
                reply = b'T05thread:01;' if command in ('s','c') else b'OK'
                sock = SocketFixture(reply)
                self.assertEqual(ExecutionRSP(sock,time.monotonic()+1).query(command),reply.decode())
    def test_memory_mutation_and_monitor_rejected(self):
        for command in ('M0,1:ff','X0,1:a','Z0,29b351,1','qRcmd,ff','P0=ff','G00'):
            sock=SocketFixture(b'OK')
            with self.subTest(command=command),self.assertRaises(ValueError):
                ExecutionRSP(sock,time.monotonic()+1).query(command)
            self.assertFalse(sock.sent)
    def test_memory_read_bounds_and_short_reply(self):
        rsp=ExecutionRSP(SocketFixture(b'00'),time.monotonic()+1)
        for address,size in ((0,0),(0,16385),(0xffffffff,2),(-1,1)):
            with self.assertRaises(ValueError):rsp.read(address,size)
        with self.assertRaises(ValueError):rsp.read(0,2)

class ProcessorReader:
    def __init__(self,enabled=False,table=0x1000,page=0x3000):
        self.calls=[];self.enabled=enabled;self.table=table;self.page=page
    def read(self,address,length):
        self.calls.append((address,length))
        if address==0xfe84fffc:return struct.pack('<I',3 if self.enabled else 0)
        if address==0xfe802048:return struct.pack('<I',self.table)
        if address==0xfe8020dc:return struct.pack('<I',1)
        if address==0x80001000:return struct.pack('<4I',self.page,0,0x4000,0)
        return bytes(length)

class ProcessorCaptureTests(unittest.TestCase):
    def test_disabled_ep_does_not_read_program_or_scratch(self):
        reader=ProcessorReader()
        with tempfile.TemporaryDirectory()as folder:
            result=capture_processors(reader,Path(folder))
            self.assertFalse(result['ep_enabled'])
            self.assertEqual(len(reader.calls),12)
            self.assertFalse((Path(folder)/'ep_p.bin').exists())
    def test_enabled_ep_records_bounded_windows_and_pages(self):
        reader=ProcessorReader(enabled=True)
        with tempfile.TemporaryDirectory()as folder:
            result=capture_processors(reader,Path(folder))
            self.assertTrue(result['ep_enabled'])
            self.assertEqual(result['scratch_first_pages'],[0x3000,0x4000])
            self.assertEqual((Path(folder)/'ep_scratch_first.bin').stat().st_size,8192)
            self.assertTrue(all(0<length<=16384 for address,length in reader.calls))
    def test_invalid_table_rejected_before_ram_read(self):
        reader=ProcessorReader(enabled=True,table=0x80000000)
        with tempfile.TemporaryDirectory()as folder,self.assertRaises(ValueError):
            capture_processors(reader,Path(folder))
        self.assertTrue(all(address>=0xfe800000 for address,length in reader.calls))
    def test_unaligned_page_rejected_before_page_read(self):
        reader=ProcessorReader(enabled=True,page=0x3001)
        with tempfile.TemporaryDirectory()as folder,self.assertRaises(ValueError):
            capture_processors(reader,Path(folder))
        self.assertFalse(any(address in (0x80003001,0x80004000)for address,length in reader.calls))

if __name__ == '__main__': unittest.main()
