"""Send bounded input in an already supervised, verified private xemu session.

The supervisor retains its original shutdown deadline and snapshot-media check.
This helper never launches another emulator or changes code/return status.
"""
import argparse
import ctypes
from ctypes import wintypes
import json
from pathlib import Path
import re
import shutil
import socket
import time

from capture_xemu_audio import ExecutionRSP
from capture_xemu_output import ROOT, digest
from probe_xemu_controller import BUTTONS, trace_input


def verify_process(pid, expected):
    kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    kernel.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    kernel.OpenProcess.restype = wintypes.HANDLE
    kernel.QueryFullProcessImageNameW.argtypes = [wintypes.HANDLE, wintypes.DWORD,
                                                wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD)]
    kernel.QueryFullProcessImageNameW.restype = wintypes.BOOL
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    handle = kernel.OpenProcess(0x1000, False, pid)
    if not handle:
        raise ctypes.WinError(ctypes.get_last_error())
    try:
        size = wintypes.DWORD(32768)
        buffer = ctypes.create_unicode_buffer(size.value)
        if not kernel.QueryFullProcessImageNameW(handle, 0, buffer, ctypes.byref(size)):
            raise ctypes.WinError(ctypes.get_last_error())
        if Path(buffer.value).resolve() != expected:
            raise ValueError('Supervisor child identity changed')
    finally:
        kernel.CloseHandle(handle)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run', type=Path, required=True)
    parser.add_argument('--name', required=True)
    parser.add_argument('--button', choices=BUTTONS, required=True)
    parser.add_argument('--press-at', type=int, default=12)
    parser.add_argument('--hold-polls', type=int, default=6)
    parser.add_argument('--polls', type=int, default=1200)
    parser.add_argument('--seconds', type=int, default=120)
    args = parser.parse_args()
    if (not re.fullmatch('[A-Za-z0-9_]+', args.name) or not 15 <= args.seconds <= 180
        or not 12 <= args.press_at < args.polls <= 2400
        or not 1 <= args.hold_polls <= 30 or args.press_at+args.hold_polls >= args.polls):
        raise ValueError('Invalid input bounds')
    run = args.run.resolve(strict=True)
    if not run.is_relative_to(ROOT/'private/test_evidence') or (run/'report.json').exists():
        raise ValueError('Use a live private supervised run')
    launch = json.loads((run/'launch.json').read_text())
    previous = json.loads((run/'input_complete.json').read_text())
    if not previous['complete'] or previous['pid'] != launch['pid']:
        raise ValueError('Initial input probe has not detached')
    exe = Path(launch['command'][0]).resolve(strict=True)
    if digest(exe) != '2965080a70f9d1a96791f8acbb062f104af92a117c6a8ce9549539a293ce86c6':
        raise ValueError('Unverified executable')
    verify_process(launch['pid'], exe)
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
    out = ROOT/'private/test_evidence'/args.name
    out.mkdir(exist_ok=False)
    for path in (Path(__file__), ROOT/'scripts/probe_xemu_controller.py', ROOT/'scripts/probe_xemu_reference.py'):
        shutil.copy2(path, out/path.name)
    report = dict(complete=False, pid=launch['pid'], supervisor=str(run), button=args.button,
                  polls=[], guest_code_written=False, guest_input_written=False)
    started = time.monotonic()
    try:
        with socket.create_connection(('127.0.0.1', 12341), timeout=.5) as connection:
            connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            rsp = ExecutionRSP(connection, started+args.seconds)
            # This xemu GDB server pauses on connection (verified with QMP).
            # Ask for its stop reason; an extra raw interrupt while already
            # paused does not emit an asynchronous stop packet.
            trace_input(rsp, original, report, out, args, started)
    except Exception as error:
        report['error'] = str(error)
        # The original supervisor closes its child even after a failed attach.
        (run/'stop.trigger').write_text('controller helper failed\n')
        raise
    finally:
        report['elapsed_seconds'] = time.monotonic()-started
        (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps(dict(complete=report['complete'], polls=len(report['polls']),
                         elapsed_seconds=report['elapsed_seconds'])))


if __name__ == '__main__':
    main()
