"""Bounded xemu GDB transport test at paused CPU reset, without game execution.

Uses a fresh private configuration and only reads registers/memory. Optional
user-owned firmware can be verified at reset; passing does not validate Xbox boot
or title behavior.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import socket
import subprocess
import time

ROOT = Path(__file__).resolve().parents[1]


def decode_payload(raw):
    result = bytearray()
    i = 0
    while i < len(raw):
        byte = raw[i]
        if byte == ord('}'):
            i += 1
            if i == len(raw):
                raise ValueError('Truncated RSP escape')
            result.append(raw[i] ^ 0x20)
        elif byte == ord('*'):
            i += 1
            if not result or i == len(raw) or raw[i] < 29:
                raise ValueError('Invalid RSP repeat')
            result.extend([result[-1]] * (raw[i] - 29))
        else:
            result.append(byte)
        i += 1
    return bytes(result)


class ReadOnlyRSP:
    def __init__(self, connection):
        self.connection = connection

    def byte(self):
        result = self.connection.recv(1)
        if not result:
            raise ConnectionError('GDB connection closed')
        return result

    def query(self, command):
        if not (command in ('?', 'g', 'qSupported') or re.fullmatch(r'm[0-9a-f]+,[0-9a-f]+', command)):
            raise ValueError('Only read-only GDB queries are allowed')
        return self._exchange(command)

    def _exchange(self, command):
        data = command.encode('ascii')
        self.connection.sendall(b'$' + data + b'#' + f'{sum(data) & 255:02x}'.encode())
        while True:
            byte = self.byte()
            if byte == b'-':
                raise ValueError('GDB rejected request checksum')
            if byte == b'$':
                break
        raw = bytearray()
        while True:
            byte = self.byte()
            if byte == b'#':
                break
            raw.extend(byte)
            if len(raw) > 65536:
                raise ValueError('Oversized RSP response')
        checksum = int(self.byte() + self.byte(), 16)
        if checksum != sum(raw) & 255:
            self.connection.sendall(b'-')
            raise ValueError('Invalid RSP response checksum')
        self.connection.sendall(b'+')
        return decode_payload(raw).decode('ascii')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--xemu', type=Path, required=True)
    parser.add_argument('--name', required=True)
    parser.add_argument('--port', type=int, default=12341)
    parser.add_argument('--bios', type=Path, help='Read-only user-provided flash ROM')
    parser.add_argument('--bootrom', type=Path, help='Read-only user-provided 512-byte MCPX ROM')
    args = parser.parse_args()
    if not re.fullmatch(r'[a-zA-Z0-9_]+', args.name) or not 1024 <= args.port <= 65535:
        raise ValueError('Invalid run name or port')
    # Refuse an already occupied port; never attach to another running emulator.
    with socket.socket() as check:
        check.bind(('127.0.0.1', args.port))
    folder = ROOT / 'private/test_evidence' / args.name
    folder.mkdir(exist_ok=False)
    exe = args.xemu.resolve(strict=True)
    config = folder / 'xemu.toml'
    config.write_text('[sys.files]\neeprom_path = ' + json.dumps(str(folder / 'eeprom.bin')) + '\n')
    command = [str(exe), '-config_path', str(config), '-display', 'none', '-S',
               '-gdb', f'tcp:127.0.0.1:{args.port}']
    firmware = {}
    for key, path in (('bios', args.bios), ('bootrom', args.bootrom)):
        if path:
            path = path.resolve(strict=True)
            data = path.read_bytes()
            if (key == 'bootrom' and len(data) != 512) or (key == 'bios' and (not data or len(data) % 65536)):
                raise ValueError('Invalid firmware size: ' + key)
            firmware[key] = dict(path=str(path), bytes=len(data), sha256=hashlib.sha256(data).hexdigest())
            command += ['-bios', str(path)] if key == 'bios' else ['-machine', 'bootrom=' + str(path)]
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = 0
    report = dict(command=command, executable_sha256=hashlib.sha256(exe.read_bytes()).hexdigest(),
                  transport_pass=False, title_execution_tested=False,
                  firmware=firmware,
                  scope='Paused reset only; no instructions executed, HDD or game loaded.')
    started = time.monotonic()
    with (folder / 'stdout.log').open('wb') as out, (folder / 'stderr.log').open('wb') as err:
        process = subprocess.Popen(command, stdout=out, stderr=err, startupinfo=startup,
                                   creationflags=subprocess.CREATE_NO_WINDOW)
        try:
            while True:
                if process.poll() is not None:
                    raise RuntimeError(f'xemu exited: {process.returncode}')
                try:
                    connection = socket.create_connection(('127.0.0.1', args.port), timeout=.2)
                    break
                except (ConnectionRefusedError, TimeoutError):
                    if time.monotonic() - started > 12:
                        raise TimeoutError('xemu GDB startup timeout')
                    time.sleep(.1)
            with connection:
                connection.settimeout(3)
                rsp = ReadOnlyRSP(connection)
                report['capabilities'] = rsp.query('qSupported')
                report['stop_reply'] = rsp.query('?')
                if not report['stop_reply'].startswith(('T', 'S')):
                    raise RuntimeError('Guest is not stopped')
                report['registers_hex'] = rsp.query('g')
                if len(bytes.fromhex(report['registers_hex'])) < 64:
                    raise RuntimeError('Incomplete register response')
                report['ram_reset_hex'] = rsp.query('m0,10')
                report['rom_reset_hex'] = rsp.query('mfffffff0,10')
                for key in ('ram_reset_hex', 'rom_reset_hex'):
                    if len(bytes.fromhex(report[key])) != 16:
                        raise RuntimeError('Incomplete memory response')
                report['registers_stable'] = rsp.query('g') == report['registers_hex']
                if not report['registers_stable']:
                    raise RuntimeError('CPU changed while paused')
                if args.bootrom:
                    report['bootrom_bytes_match'] = bytes.fromhex(rsp.query('mfffffe00,200')) == args.bootrom.read_bytes()
                    if not report['bootrom_bytes_match']:
                        raise RuntimeError('MCPX mapped bytes differ')
                if args.bios:
                    report['bios_prefix_matches'] = bytes.fromhex(rsp.query('mff000000,40')) == args.bios.read_bytes()[:64]
                    if not report['bios_prefix_matches']:
                        raise RuntimeError('Flash ROM mapped bytes differ')
                report['transport_pass'] = True
        finally:
            if process.poll() is None:
                process.terminate()
            process.wait(timeout=5)
            report['firmware_unchanged'] = all(hashlib.sha256(Path(f['path']).read_bytes()).hexdigest() == f['sha256']
                                                for f in firmware.values())
            report['elapsed_seconds'] = time.monotonic() - started
            (folder / 'report.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k not in ('registers_hex', 'command')}, indent=2))
    if not report['firmware_unchanged']:
        raise RuntimeError('Firmware changed during probe')


if __name__ == '__main__':
    main()
