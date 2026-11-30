"""Boot an isolated xemu reference and capture original listener/GP state via GDB.

Only execution controls and hardware breakpoints are added to the read-only RSP
client. No guest-memory writes or software breakpoints are used. On success xemu
is detached and left running for immediate visual inspection by the operator.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import socket
import struct
import subprocess
import time

from probe_xemu_reference import ReadOnlyRSP, ROOT


class ExecutionRSP(ReadOnlyRSP):
    def __init__(self, connection, deadline):
        super().__init__(connection)
        self.deadline = deadline

    def byte(self):
        while time.monotonic() < self.deadline:
            try:
                return super().byte()
            except socket.timeout:
                pass
        raise TimeoutError('Bounded reference execution expired')

    def query(self, command):
        if command in ('c', 's', 'D') or re.fullmatch(r'[Zz]1,[0-9a-f]+,1', command):
            return self._exchange(command)
        return super().query(command)

    def read(self, address, length):
        if not 0 <= address <= 0xffffffff or not 0 < length <= 16384 or address + length > 0x100000000:
            raise ValueError('Invalid bounded memory read')
        result = bytearray()
        while len(result) < length:
            size = min(512, length - len(result))
            part = bytes.fromhex(self.query(f'm{address+len(result):x},{size:x}'))
            if len(part) != size:
                raise ValueError('Short guest memory read')
            result.extend(part)
        return bytes(result)


def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def capture_processors(rsp, out):
    """Read documented DSP windows at the existing stopped listener entry."""
    offsets = (0x2040, 0x2044, 0x2048, 0x204c, 0x20d4, 0x20d8, 0x20dc, 0x20e0,
               0x3fffc, 0x4fffc)
    registers = {f'{offset:05x}': struct.unpack('<I', rsp.read(0xfe800000+offset, 4))[0]
                 for offset in offsets}
    result = dict(registers=registers, ep_enabled=(registers['4fffc'] & 3) == 3,
                  capture_point='original listener entry before parameter transfer')
    for name, address, length in (('gp_fifos',0xfe803020,0x80),('ep_fifos',0xfe804020,0x80)):
        (out/(name+'.bin')).write_bytes(rsp.read(address,length))
    if result['ep_enabled']:
        for name, address, length in (('ep_x',0xfe840000,0x3000),('ep_y',0xfe846000,0x400),
                                      ('ep_p',0xfe84a000,0x4000)):
            (out/(name+'.bin')).write_bytes(rsp.read(address,length))
        # Only the first two scratch pages needed for a bootstrap snapshot.
        table=registers['02048']; maximum=registers['020dc']
        if not 0 < table < 0x4000000 or maximum < 1:
            raise ValueError('Unexpected original EP scratch table')
        entries=rsp.read(0x80000000+table,16)
        pages=[struct.unpack_from('<I',entries,i*8)[0] for i in range(2)]
        if any(p & 0xfff or p+4096 > 0x4000000 for p in pages):
            raise ValueError('Unexpected original EP scratch page')
        (out/'ep_scratch_first.bin').write_bytes(b''.join(rsp.read(0x80000000+p,4096) for p in pages))
        result['scratch_first_pages']=pages
    (out/'processors.json').write_text(json.dumps(result,indent=2)+'\n')
    return result


def quit_reference(process):
    with socket.create_connection(('127.0.0.1',12342),timeout=3) as connection:
        stream=connection.makefile('rwb')
        if 'QMP' not in json.loads(stream.readline()):
            raise RuntimeError('Missing QMP greeting')
        for command in ('qmp_capabilities','quit'):
            stream.write((json.dumps(dict(execute=command))+'\n').encode());stream.flush()
            while True:
                response=json.loads(stream.readline())
                if 'error' in response:raise RuntimeError(str(response))
                if 'return' in response:break
    return process.wait(timeout=10)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reference', type=Path, required=True)
    parser.add_argument('--name', required=True)
    parser.add_argument('--xemu', type=Path, required=True)
    parser.add_argument('--seconds', type=int, default=90)
    parser.add_argument('--processors', action='store_true', help='Capture DSP routing registers and enabled EP memory')
    parser.add_argument('--quit-after-capture', action='store_true', help='Close isolated reference via QMP after capture')
    parser.add_argument('--wave-formats', action='store_true', help='Capture original PCM normalization through the 44.1-kHz stereo movie voice')
    parser.add_argument('--pcm-unlock', action='store_true', help='Continue format capture through eight original movie buffer unlocks')
    args = parser.parse_args()
    if args.pcm_unlock:args.wave_formats=True
    if not re.fullmatch(r'[A-Za-z0-9_]+', args.name) or not 15 <= args.seconds <= 120:
        raise ValueError('Invalid name or deadline')
    reference = args.reference.resolve(strict=True)
    if not reference.is_relative_to(ROOT/'private'):
        raise ValueError('Use an isolated private reference folder')
    for port in (12341, 12342):
        with socket.socket() as check:
            check.bind(('127.0.0.1', port))
    out = ROOT/'private/test_evidence'/args.name
    out.mkdir(exist_ok=False)
    xbe = ROOT/'private/extracted/default.xbe'
    if sha(xbe) != '890b23438f510c2b716eadc0da98040dcd927059d63a292fbe11a557771b5aa3':
        raise ValueError('Unreviewed title binary')
    sections = json.loads(xbe.with_name('default_analysis.json').read_text())['sections']
    xbe_bytes = xbe.read_bytes()
    def original(address, length):
        for section in sections:
            base, size, raw = (int(section[k], 0) if isinstance(section[k], str) else section[k]
                               for k in ('virtual_addr', 'raw_size', 'raw_addr'))
            if base <= address and address + length <= base + size:
                return xbe_bytes[raw+address-base:raw+address-base+length]
        raise ValueError('Address outside original sections')
    command = [str(args.xemu.resolve(strict=True)), '-config_path', str(reference/'xemu.toml'),
               '-dvd_path', str(reference/'punisher.xiso.iso'), '-snapshot', '-S',
               '-gdb', 'tcp:127.0.0.1:12341', '-qmp', 'tcp:127.0.0.1:12342,server=on,wait=off']
    report = dict(command=command, executable_sha256=sha(args.xemu), xbe_sha256=sha(xbe),
                  complete=False, captures=[], guest_memory_written=False)
    started = time.monotonic()
    with (out/'stdout.log').open('wb') as stdout, (out/'stderr.log').open('wb') as stderr:
        process = subprocess.Popen(command, cwd=out, stdout=stdout, stderr=stderr,
                                   creationflags=subprocess.CREATE_NO_WINDOW)
        report['pid'] = process.pid
        (out/'launch.json').write_text(json.dumps(report, indent=2)+'\n')
        try:
            while True:
                if process.poll() is not None:
                    raise RuntimeError(f'xemu exited: {process.returncode}')
                try:
                    connection = socket.create_connection(('127.0.0.1', 12341), timeout=.25)
                    break
                except (ConnectionRefusedError, TimeoutError):
                    if time.monotonic()-started > 15:
                        raise TimeoutError('GDB startup timed out')
                    time.sleep(.1)
            with connection:
                connection.settimeout(.5)
                rsp = ExecutionRSP(connection, started+args.seconds)
                report['reset_stop'] = rsp.query('?')
                address = 0x29a635 if args.wave_formats else 0x29a1e2
                if rsp.query(f'Z1,{address:x},1') != 'OK':
                    raise RuntimeError('Hardware breakpoint rejected')
                print('Booting original title; waiting for '+('PCM format'if args.wave_formats else'listener entry'), flush=True)
                pcm_count=0
                for index in range(64 if args.wave_formats else 9):
                    stop = rsp.query('c')
                    regs = struct.unpack('<16I', bytes.fromhex(rsp.query('g'))[:64])
                    if not stop.startswith(('T05', 'S05')) or regs[8] != address:
                        raise RuntimeError(f'Unexpected guest stop {stop}, EIP={regs[8]:08x}')
                    code = rsp.read(address, 16)
                    if code != original(address, 16):
                        raise RuntimeError('Breakpoint bytes do not match original title')
                    stack = struct.unpack('<7I', rsp.read(regs[4], 28))
                    entry = dict(index=index, address=address, registers=list(regs), stack=list(stack), code_hex=code.hex())
                    report['captures'].append(entry)
                    if args.pcm_unlock and address==0x2971d7:
                        entry['kind']='pcm_unlock';entry['pcm_index']=pcm_count
                        for segment,(pointer,length)in enumerate(((stack[2],stack[3]),(stack[4],stack[5]))):
                            if not 0<=length<=131072:raise ValueError('Unexpected PCM unlock size')
                            if length:
                                value=b''.join(rsp.read(pointer+offset,min(16384,length-offset))for offset in range(0,length,16384))
                                (out/f'pcm_{pcm_count}_{segment}.bin').write_bytes(value)
                        pcm_count+=1
                        if pcm_count==8:report['complete']=True;break
                        if rsp.query(f'z1,{address:x},1')!='OK':raise RuntimeError('Cannot remove PCM breakpoint')
                        if not rsp.query('s').startswith(('T05','S05')):raise RuntimeError('Cannot step PCM entry')
                        if rsp.query(f'Z1,{address:x},1')!='OK':raise RuntimeError('Cannot restore PCM breakpoint')
                        continue
                    if args.wave_formats:
                        source=rsp.read(stack[2],18);(out/f'wave_{index}.bin').write_bytes(source)
                        tag,channels,rate,average,align,bits,extra=struct.unpack('<HHIIHHH',source)
                        entry.update(tag=tag,channels=channels,rate=rate,average=average,align=align,bits=bits,extra=extra)
                        return_address=stack[0]
                        if rsp.query(f'z1,{address:x},1')!='OK' or rsp.query(f'Z1,{return_address:x},1')!='OK':
                            raise RuntimeError('Cannot set normalization return breakpoint')
                        returned=rsp.query('c');after=struct.unpack('<16I',bytes.fromhex(rsp.query('g'))[:64])
                        if not returned.startswith(('T05','S05')) or after[8]!=return_address or rsp.read(return_address,16)!=original(return_address,16):
                            raise RuntimeError('Unexpected original normalization return')
                        (out/f'normalized_{index}.bin').write_bytes(rsp.read(stack[1],12))
                        if rsp.query(f'z1,{return_address:x},1')!='OK' or rsp.query(f'Z1,{address:x},1')!='OK':
                            raise RuntimeError('Cannot restore normalization entry breakpoint')
                        if channels==2 and rate==44100:
                            if args.pcm_unlock:
                                if rsp.query(f'z1,{address:x},1')!='OK':raise RuntimeError('Cannot remove format breakpoint')
                                address=0x2971d7
                                if rsp.query(f'Z1,{address:x},1')!='OK':raise RuntimeError('Cannot set PCM breakpoint')
                                continue
                            report['complete']=True;break
                        continue
                    if index == 0:
                        if args.processors:
                            report['processors']=capture_processors(rsp,out)
                        (out/'listener.bin').write_bytes(rsp.read(stack[2], 48))
                        for i, (state, length) in enumerate(((0xfe830200,2216),(0xfe830aa8,372),
                                (0xfe830c1c,156),(0xfe830cb8,156),(0xfe830d54,156),(0xfe830df0,156))):
                            (out/f'gp_state_{i}.bin').write_bytes(rsp.read(state,length))
                        if rsp.query(f'z1,{address:x},1') != 'OK':
                            raise RuntimeError('Cannot remove listener breakpoint')
                        address = 0x29b351
                        if rsp.query(f'Z1,{address:x},1') != 'OK':
                            raise RuntimeError('Cannot set transfer breakpoint')
                    else:
                        effect, offset, pointer, length, flags = stack[1:6]
                        if not 0 < length <= 16384:
                            raise ValueError('Unexpected effect transfer length')
                        (out/f'transfer_{index}.bin').write_bytes(rsp.read(pointer,length))
                        entry.update(effect=effect,offset=offset,length=length,flags=flags)
                        if effect == 0 and offset == 0x118 and length == 0x108:
                            report['complete'] = True
                            break
                        # A raw RSP client must step past its own hardware
                        # breakpoint before reinserting it for the next call.
                        if rsp.query(f'z1,{address:x},1') != 'OK':
                            raise RuntimeError('Cannot temporarily remove breakpoint')
                        stepped = rsp.query('s')
                        after = struct.unpack('<16I', bytes.fromhex(rsp.query('g'))[:64])
                        if not stepped.startswith(('T05','S05')) or after[8] == address:
                            raise RuntimeError('Could not step past captured entry')
                        if rsp.query(f'Z1,{address:x},1') != 'OK':
                            raise RuntimeError('Cannot reinsert transfer breakpoint')
                if rsp.query(f'z1,{address:x},1') != 'OK':
                    raise RuntimeError('Cannot remove transfer breakpoint')
                if not report['complete']:
                    raise RuntimeError('No reverb parameter transfer within event budget')
                if rsp.query('D') != 'OK':
                    raise RuntimeError('Cannot detach cleanly')
            if args.quit_after_capture:
                report['exit_code']=quit_reference(process)
        except Exception as error:
            report['error'] = str(error)
            if process.poll() is None:
                process.terminate()
                process.wait(timeout=10)
            raise
        finally:
            report['elapsed_seconds'] = time.monotonic()-started
            report['files'] = {p.name:sha(p) for p in out.glob('*.bin')}
            (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps(dict(complete=report['complete'],pid=process.pid,elapsed_seconds=report['elapsed_seconds']),indent=2))
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
