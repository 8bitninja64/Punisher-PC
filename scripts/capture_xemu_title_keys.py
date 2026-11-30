"""Read original per-title kernel exports at the unmodified XBE entry point.

Uses the existing bounded GDB hardware-breakpoint transport. Key bytes stay in
ignored private evidence; stdout contains only validation status and hashes.
This establishes the original save-signature contract without navigating menus.
"""
import argparse
import json
from pathlib import Path
import re
import shutil
import socket
import struct
import subprocess
import time
import tomllib

from capture_xemu_audio import ExecutionRSP
from capture_xemu_output import QMP, digest, ROOT


def number(value):
    return int(value, 0) if isinstance(value, str) else value


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--xemu', type=Path, required=True)
    parser.add_argument('--name', required=True)
    args = parser.parse_args()
    if not re.fullmatch('[A-Za-z0-9_]+', args.name):
        raise ValueError('Use a simple evidence name')
    exe = args.xemu.resolve(strict=True)
    if digest(exe) != '2965080a70f9d1a96791f8acbb062f104af92a117c6a8ce9549539a293ce86c6':
        raise ValueError('Unverified xemu executable')
    xbe = ROOT/'private/extracted/default.xbe'
    if digest(xbe) != '890b23438f510c2b716eadc0da98040dcd927059d63a292fbe11a557771b5aa3':
        raise ValueError('Unverified title')
    metadata = json.loads(xbe.with_name('default_analysis.json').read_text())
    entry = number(metadata['entry_point'])
    data = xbe.read_bytes()
    original = None
    for section in metadata['sections']:
        base, size, raw = [number(section[k]) for k in ('virtual_addr','raw_size','raw_addr')]
        if base <= entry and entry+16 <= base+size:
            original = data[raw+entry-base:raw+entry-base+16]
    if original is None:
        raise ValueError('Original entry outside file sections')
    slots = {i['ordinal']:number(i['thunk_addr']) for i in metadata['kernel_imports']}
    reference = ROOT/'private/test_evidence/xemu_title_reference_01'
    config = (reference/'xemu.toml').read_text()
    files = {k:Path(v) for k,v in tomllib.loads(config)['sys']['files'].items()}
    if any(not p.resolve().is_relative_to(ROOT/'private') for p in files.values()):
        raise ValueError('Use isolated private reference files')
    before = {k:digest(p) for k,p in files.items()}
    out = ROOT/'private/test_evidence'/args.name
    out.mkdir(exist_ok=False)
    shutil.copy2(files['eeprom_path'],out/'eeprom.bin')
    config = config.replace(str(files['eeprom_path']),str(out/'eeprom.bin'))
    (out/'xemu.toml').write_text(config)
    disc = reference/'punisher.xiso.iso'
    if digest(disc) != '7955310c6987b2745d1b7e9fb45f730357247b8fee0d88251997f92a1c1ce792':
        raise ValueError('Reference disc differs')
    for port in (12341,12342):
        with socket.socket() as check:
            check.bind(('127.0.0.1',port))
    command = [str(exe),'-config_path',str(out/'xemu.toml'),'-dvd_path',str(disc),
               '-snapshot','-S','-gdb','tcp:127.0.0.1:12341',
               '-qmp','tcp:127.0.0.1:12342,server=on,wait=off']
    report = dict(complete=False,command=command,entry=entry,
                  guest_memory_written=False,reference_hashes_before=before,exports={})
    started = time.monotonic()
    with (out/'stdout.log').open('wb') as stdout, (out/'stderr.log').open('wb') as stderr:
        process = subprocess.Popen(command,cwd=out,stdout=stdout,stderr=stderr,
                                   creationflags=subprocess.CREATE_NO_WINDOW)
        report['pid'] = process.pid
        try:
            while True:
                if process.poll() is not None:
                    raise RuntimeError(f'xemu exited {process.returncode}')
                try:
                    connection = socket.create_connection(('127.0.0.1',12341),timeout=.25)
                    break
                except (ConnectionRefusedError,TimeoutError):
                    if time.monotonic()-started > 15:
                        raise TimeoutError('GDB startup deadline')
                    time.sleep(.1)
            with connection:
                connection.settimeout(.5)
                rsp = ExecutionRSP(connection,started+90)
                report['reset_stop'] = rsp.query('?')
                if rsp.query(f'Z1,{entry:x},1') != 'OK':
                    raise RuntimeError('Entry breakpoint rejected')
                print('Waiting for original XBE entry; no menu input required',flush=True)
                stop = rsp.query('c')
                regs = struct.unpack('<16I',bytes.fromhex(rsp.query('g'))[:64])
                if not stop.startswith(('T05','S05')) or regs[8] != entry or rsp.read(entry,16) != original:
                    raise ValueError('Original entry/code verification failed')
                report['entry_code_verified'] = True
                for ordinal,length,name in ((325,16,'signature'),(354,256,'alternate'),(353,16,'lan')):
                    address = struct.unpack('<I',rsp.read(slots[ordinal],4))[0]
                    if not 0x80010000 <= address < 0x84000000-length:
                        raise ValueError('Resolved key export is not in kernel RAM')
                    value = rsp.read(address,length)
                    path = out/(name+'.bin')
                    path.write_bytes(value)
                    report['exports'][name] = dict(ordinal=ordinal,slot=slots[ordinal],address=address,
                                                  bytes=length,all_zero=not any(value),sha256=digest(path))
                if rsp.query(f'z1,{entry:x},1') != 'OK' or rsp.query('D') != 'OK':
                    raise RuntimeError('Could not remove breakpoint/detach')
                report['complete'] = True
        except Exception as error:
            report['error'] = str(error)
            raise
        finally:
            if process.poll() is None:
                try:
                    with socket.create_connection(('127.0.0.1',12342),timeout=2) as connection:
                        QMP(connection).command('quit')
                    process.wait(timeout=10)
                except (OSError,RuntimeError,subprocess.TimeoutExpired) as error:
                    report['quit_error'] = str(error)
                    process.kill()
            process.wait()
            report['exit_code'] = process.returncode
            report['elapsed_seconds'] = time.monotonic()-started
            report['reference_unchanged'] = all(digest(p)==before[k] for k,p in files.items())
            (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report,indent=2))


if __name__ == '__main__':
    main()
