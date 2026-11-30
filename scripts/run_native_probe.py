"""Bounded native execution with private saves, diagnostics and real exit status."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import subprocess
import time

ROOT = Path(__file__).resolve().parents[1]

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--seconds', type=int, default=20)
    ap.add_argument('--watchdog', type=int, default=5)
    ap.add_argument('--name', default='native_startup')
    args = ap.parse_args()
    if args.watchdog < 1 or args.seconds <= args.watchdog:
        raise ValueError('seconds must exceed a positive watchdog duration')
    if not args.name.replace('_', '').isalnum():
        raise ValueError('invalid evidence name')
    xbe = ROOT / 'private/extracted/default.xbe'
    if hashlib.sha256(xbe.read_bytes()).hexdigest() != '890b23438f510c2b716eadc0da98040dcd927059d63a292fbe11a557771b5aa3':
        raise ValueError('XBE hash mismatch')
    (ROOT / 'private/saves').mkdir(parents=True, exist_ok=True)
    exe = ROOT / 'build/native/RelWithDebInfo/punisher_probe.exe'
    evidence = ROOT / 'private/test_evidence'
    env = {**os.environ, 'RECOMP_STUB_LOG':'1', 'RECOMP_UNIMPL_TRAP':'1', 'RECOMP_WATCHDOG_SECS':str(args.watchdog)}
    started = time.monotonic()
    timed_out = False
    with (evidence / f'{args.name}.log').open('w') as log:
        process = subprocess.Popen([str(exe)], cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT,
                                   creationflags=subprocess.CREATE_NO_WINDOW)
        try:
            code = process.wait(timeout=args.seconds)
        except subprocess.TimeoutExpired:
            timed_out = True
            process.kill()
            code = process.wait()
    result = dict(exit_code=code, timed_out=timed_out, elapsed_seconds=round(time.monotonic()-started, 3))
    (evidence / f'{args.name}.json').write_text(json.dumps(result, indent=2))
    print(json.dumps(result))

if __name__ == '__main__':
    main()
