"""Bounded original XInput return tracing and optional controller input.

Hardware breakpoint only; original instructions/return status stay unchanged.
The optional press alters only the successful call's packet/buttons, verified
by readback. Axes, game state, signatures and save payloads are untouched.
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
from capture_xemu_output import QMP, ROOT, digest

ENTRY = 0x330a06
RETURN = 0x330a76
BUTTONS = {'none': (0, None), 'start': (0x10, None), 'a': (0, 0),
           'b': (0, 1), 'up': (1, None), 'down': (2, None)}


def input_bytes(original, button, packet):
    if len(original) != 22 or button not in BUTTONS or not 0 <= packet <= 0xffffffff:
        raise ValueError('Invalid controller input')
    digital, analog = BUTTONS[button]
    value = bytearray(struct.pack('<IH', packet, digital) + bytes(8))
    if analog is not None:
        value[6+analog] = 255
    return bytes(value) + original[14:]


def write_input(rsp, address, original, button, packet, stack):
    # A separate, deliberately narrow mutation entry point. ExecutionRSP's
    # general query method continues to reject memory/register/code writes.
    # This verified caller passes its local at ESP+0x28 before pushing two
    # arguments and the return address. Original execution uses a high virtual
    # thread stack, so physical-RAM bounds are not valid pointer bounds here.
    if not 0x10000 <= stack < 0xff000000 or address != stack+0x34:
        raise ValueError('Controller result is not the verified stack local')
    updated = input_bytes(original, button, packet)
    if rsp.read(address, 22) != original:
        raise ValueError('Controller result changed before input')
    if rsp._exchange(f'M{address:x},e:{updated[:14].hex()}') != 'OK':
        raise RuntimeError('Controller input write rejected')
    if rsp.read(address, 22) != updated:
        raise RuntimeError('Controller input readback differs')
    return updated


def trace_input(rsp, original, report, out, args, started):
    report['reset_stop'] = rsp.query('?')
    if not report['reset_stop'].startswith(('S', 'T')):
        raise RuntimeError('Guest is not stopped')
    if rsp.query(f'Z1,{RETURN:x},1') != 'OK':
        raise RuntimeError('Input return breakpoint rejected')
    print('Waiting for original successful controller reads', flush=True)
    handle = None
    packet = 0
    last_button = 'none'
    request_id = 0
    queued_button, queued_until = 'none', 0
    for index in range(args.polls):
        stop = rsp.query('c')
        regs = struct.unpack('<16I', bytes.fromhex(rsp.query('g'))[:64])
        if not stop.startswith(('S05', 'T05')) or regs[8] != RETURN:
            raise RuntimeError('Unexpected input breakpoint stop')
        if index == 0 and rsp.read(ENTRY, RETURN+3-ENTRY) != original(ENTRY, RETURN+3-ENTRY):
            raise ValueError('Original input function bytes differ')
        caller, current_handle, pointer = struct.unpack('<3I', rsp.read(regs[4], 12))
        if (caller != 0x1896ba or rsp.read(caller-11, 27) != original(caller-11, 27)):
            raise ValueError('Original caller differs')
        row = dict(index=index, elapsed=time.monotonic()-started, eax=regs[0],
                   caller=caller, handle=current_handle, pointer=pointer, stack=regs[4])
        report['polls'].append(row)
        if regs[0] != 0:
            raise RuntimeError('Original input did not succeed: '+hex(regs[0]))
        if handle is None:
            handle = current_handle
        if current_handle != handle:
            raise ValueError('Multiple controller handles; refine selection')
        state = rsp.read(pointer, 22)
        row['before'] = state.hex()
        if args.button != 'none':
            if index == 0:
                packet = (struct.unpack_from('<I', state)[0]+1) & 0xffffffff
            button = args.button if args.press_at <= index < args.press_at+args.hold_polls else 'none'
            request_path = out/'press.json'
            if request_path.exists():
                request = json.loads(request_path.read_text())
                if (set(request) != {'id', 'button', 'hold_polls'}
                    or type(request['id']) is not int or not 1 <= request['id'] <= 100
                    or request['button'] not in BUTTONS
                    or type(request['hold_polls']) is not int or not 1 <= request['hold_polls'] <= 30):
                    raise ValueError('Invalid bounded input request')
                if request['id'] > request_id:
                    request_id = request['id']
                    queued_button = request['button']
                    queued_until = min(index+request['hold_polls'], args.polls-1)
                    (out/'press_ack.json').write_text(json.dumps(dict(request=request, poll=index)))
            if index < queued_until:
                button = queued_button
            if (out/'release.trigger').exists():
                button = 'none'
            if button != last_button:
                packet = (packet+1) & 0xffffffff
            last_button = button
            row['button'] = button
            row['request_id'] = request_id
            row['after'] = write_input(rsp, pointer, state, button, packet, regs[4]).hex()
            report['guest_input_written'] = True
        if index % 30 == 0:
            (out/'partial.json').write_text(json.dumps(report, indent=2)+'\n')
            print(f'poll {index}: original success, input {row.get("button", "observe")}', flush=True)
        if rsp.query(f'z1,{RETURN:x},1') != 'OK':
            raise RuntimeError('Cannot remove input breakpoint')
        # A single step can stop on interrupt delivery instead of at the
        # caller. Wait for the verified caller instruction with a hardware
        # breakpoint, allowing the original kernel to handle interrupts.
        if rsp.query(f'Z1,{caller:x},1') != 'OK':
            raise RuntimeError('Cannot set caller breakpoint')
        stepped = rsp.query('c')
        after = struct.unpack('<16I', bytes.fromhex(rsp.query('g'))[:64])
        row['returned'] = dict(stop=stepped, eip=after[8], esp=after[4], eax=after[0])
        if (not stepped.startswith(('T05', 'S05')) or after[8] != caller
            or after[4] != regs[4]+12 or after[0] != regs[0]):
            raise ValueError('Original stdcall return did not preserve status/stack')
        if rsp.query(f'z1,{caller:x},1') != 'OK':
            raise RuntimeError('Cannot remove caller breakpoint')
        if (out/'release.trigger').exists() and (args.button == 'none' or last_button == 'none'):
            report['stop_reason'] = 'Requested release after verified return'
            break
        if index+1 < args.polls and rsp.query(f'Z1,{RETURN:x},1') != 'OK':
            raise RuntimeError('Cannot restore input breakpoint')
    if rsp.query('D') != 'OK':
        raise RuntimeError('Cannot detach')
    report['complete'] = True
    (out/'input_complete.json').write_text(json.dumps(report, indent=2)+'\n')
    print('Input probe complete; observing until deadline/stop.trigger', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--xemu', type=Path, required=True)
    parser.add_argument('--prepared', type=Path, required=True)
    parser.add_argument('--name', required=True)
    parser.add_argument('--button', choices=BUTTONS, default='none')
    parser.add_argument('--press-at', type=int, default=90)
    parser.add_argument('--hold-polls', type=int, default=6)
    parser.add_argument('--polls', type=int, default=180)
    parser.add_argument('--seconds', type=int, default=240)
    args = parser.parse_args()
    if (not re.fullmatch('[A-Za-z0-9_]+', args.name) or not 30 <= args.seconds <= 600
        or not 12 <= args.press_at < args.polls <= 6000
        or not 1 <= args.hold_polls <= 30 or args.press_at+args.hold_polls >= args.polls):
        raise ValueError('Invalid bounded probe options')
    exe = args.xemu.resolve(strict=True)
    if digest(exe) != '2965080a70f9d1a96791f8acbb062f104af92a117c6a8ce9549539a293ce86c6':
        raise ValueError('Unverified xemu')
    prepared = args.prepared.resolve(strict=True)
    if not prepared.is_relative_to(ROOT/'private/test_evidence'):
        raise ValueError('Use isolated preparation')
    receipt = json.loads((prepared/'prepare.json').read_text())
    config = (prepared/'xemu.toml').read_text()
    files = {k: Path(v) for k, v in tomllib.loads(config)['sys']['files'].items()}
    if (not receipt['accepted'] or not receipt['synthetic']['passed']
        or any(not p.resolve().is_relative_to(ROOT/'private') for p in files.values())
        or files['hdd_path'].resolve() != prepared/'checkpoint.raw'):
        raise ValueError('Unverified preparation')
    before = {k: digest(p) for k, p in files.items()}
    if before['hdd_path'] != receipt['disk_sha256']:
        raise ValueError('Prepared disk changed')
    disc = ROOT/'private/test_evidence/xemu_title_reference_01/punisher.xiso.iso'
    if digest(disc) != '7955310c6987b2745d1b7e9fb45f730357247b8fee0d88251997f92a1c1ce792':
        raise ValueError('Reference disc changed')
    xbe = ROOT/'private/extracted/default.xbe'
    if digest(xbe) != '890b23438f510c2b716eadc0da98040dcd927059d63a292fbe11a557771b5aa3':
        raise ValueError('Title changed')
    data = xbe.read_bytes()
    sections = json.loads(xbe.with_name('default_analysis.json').read_text())['sections']
    def original(address, length):
        for section in sections:
            base, size, raw = [int(section[k], 0) if isinstance(section[k], str) else section[k]
                               for k in ('virtual_addr', 'raw_size', 'raw_addr')]
            if base <= address and address+length <= base+size:
                return data[raw+address-base:raw+address-base+length]
        raise ValueError('Address outside original sections')
    if original(RETURN, 3) != bytes.fromhex('c20800'):
        raise ValueError('Unexpected XInput stdcall return')
    for port in (12341, 12342):
        with socket.socket() as check:
            check.bind(('127.0.0.1', port))
    out = ROOT/'private/test_evidence'/args.name
    out.mkdir(exist_ok=False)
    shutil.copy2(__file__, out/Path(__file__).name)
    shutil.copy2(files['eeprom_path'], out/'eeprom.bin')
    config = config.replace(json.dumps(str(files['eeprom_path'])), json.dumps(str(out/'eeprom.bin')))
    (out/'xemu.toml').write_text(config)
    command = [str(exe), '-config_path', str(out/'xemu.toml'), '-dvd_path', str(disc),
               '-snapshot', '-S', '-gdb', 'tcp:127.0.0.1:12341',
               '-qmp', 'tcp:127.0.0.1:12342,server=on,wait=off']
    report = dict(complete=False, command=command, button=args.button, polls=[],
                  guest_code_written=False, guest_input_written=False,
                  reference_hashes_before=before)
    started = time.monotonic()
    with (out/'stdout.log').open('wb') as stdout, (out/'stderr.log').open('wb') as stderr:
        process = subprocess.Popen(command, cwd=out, stdout=stdout, stderr=stderr,
                                   creationflags=subprocess.CREATE_NO_WINDOW)
        report['pid'] = process.pid
        (out/'launch.json').write_text(json.dumps(report, indent=2)+'\n')
        try:
            while True:
                if process.poll() is not None:
                    raise RuntimeError('xemu exited '+str(process.returncode))
                try:
                    connection = socket.create_connection(('127.0.0.1', 12341), timeout=.25)
                    break
                except (ConnectionRefusedError, TimeoutError):
                    if time.monotonic()-started > 15:
                        raise TimeoutError('GDB startup timeout')
                    time.sleep(.1)
            with connection:
                connection.settimeout(.5)
                connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                rsp = ExecutionRSP(connection, started+args.seconds)
                trace_input(rsp, original, report, out, args, started)
            while process.poll() is None and time.monotonic()-started < args.seconds:
                if (out/'stop.trigger').exists():
                    break
                time.sleep(.25)
        except Exception as error:
            report['error'] = str(error)
            raise
        finally:
            if process.poll() is None:
                try:
                    with socket.create_connection(('127.0.0.1', 12342), timeout=2) as connection:
                        QMP(connection).command('quit')
                    process.wait(timeout=10)
                except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
                    report['quit_error'] = str(error)
                    process.kill()
            process.wait()
            report['exit_code'] = process.returncode
            report['elapsed_seconds'] = time.monotonic()-started
            report['reference_unchanged'] = all(digest(p) == before[k] for k, p in files.items())
            (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps({k:v for k,v in report.items() if k != 'polls'}, indent=2))


if __name__ == '__main__':
    main()
