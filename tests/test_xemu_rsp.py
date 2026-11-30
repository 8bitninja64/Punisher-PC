import importlib.util
from pathlib import Path
import unittest

spec = importlib.util.spec_from_file_location('probe_xemu', Path(__file__).resolve().parents[1] / 'scripts/probe_xemu_reference.py')
probe = importlib.util.module_from_spec(spec)
spec.loader.exec_module(probe)


class SocketFixture:
    def __init__(self, data):
        self.data, self.sent = bytearray(data), bytearray()
    def recv(self, count):
        result = bytes(self.data[:count])
        del self.data[:count]
        return result
    def sendall(self, data):
        self.sent.extend(data)


class RSPTests(unittest.TestCase):
    def test_ack_and_fragmented_reply(self):
        raw = b'0* '
        sock = SocketFixture(b'+$' + raw + b'#' + f'{sum(raw) & 255:02x}'.encode())
        self.assertEqual(probe.ReadOnlyRSP(sock).query('g'), '0000')
        self.assertTrue(sock.sent.endswith(b'+'))
    def test_invalid_checksum(self):
        sock = SocketFixture(b'+$T05#00')
        with self.assertRaises(ValueError):
            probe.ReadOnlyRSP(sock).query('?')
        self.assertTrue(sock.sent.endswith(b'-'))
    def test_escape_and_truncation(self):
        self.assertEqual(probe.decode_payload(b'}\x03'), b'#')
        for raw in (b'}', b'* ', b'0*'):
            with self.assertRaises(ValueError):
                probe.decode_payload(raw)
    def test_execution_and_writes_rejected(self):
        for command in ('c', 's', 'M0,1:ff', 'Z0,1234,1', 'qRcmd,ff'):
            with self.assertRaises(ValueError):
                probe.ReadOnlyRSP(SocketFixture(b'')).query(command)
    def test_disconnect(self):
        with self.assertRaises(ConnectionError):
            probe.ReadOnlyRSP(SocketFixture(b'+')).query('g')


if __name__ == '__main__':
    unittest.main()
