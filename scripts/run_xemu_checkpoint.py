"""Run a prepared checkpoint disk with snapshot writes and a bounded supervisor.

This reference session is for observing original save loading/rendering, not
native performance measurement. Input is ordinary controller/keyboard input.
No guest memory patching; private media and the baseline disk remain read-only.
"""
import argparse
import json
from pathlib import Path
import re
import shutil
import socket
import subprocess
import time
import tomllib

from capture_xemu_output import QMP, digest, ROOT


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--prepared', type=Path, required=True)
    parser.add_argument('--name', required=True)
    parser.add_argument('--xemu', type=Path, required=True)
    parser.add_argument('--seconds', type=int, default=300)
    args = parser.parse_args()
    if not re.fullmatch('[A-Za-z0-9_]+', args.name) or not 30 <= args.seconds <= 600:
        raise ValueError('Use a simple name and a 30-600 second bound')
    prepared = args.prepared.resolve(strict=True)
    if not prepared.is_relative_to(ROOT/'private/test_evidence'):
        raise ValueError('Use an isolated private preparation')
    receipt = json.loads((prepared/'prepare.json').read_text())
    if not receipt['accepted'] or not receipt['synthetic']['passed']:
        raise ValueError('Preparation has not passed')
    disk = prepared/'checkpoint.raw'
    if digest(disk) != receipt['disk_sha256']:
        raise ValueError('Prepared disk changed')
    exe = args.xemu.resolve(strict=True)
    exe_hash = digest(exe)
    if exe_hash != '2965080a70f9d1a96791f8acbb062f104af92a117c6a8ce9549539a293ce86c6':
        raise ValueError('Unverified xemu executable')
    out = ROOT/'private/test_evidence'/args.name
    out.mkdir(exist_ok=False)
    config = (prepared/'xemu.toml').read_text()
    files = {k: Path(v) for k, v in tomllib.loads(config)['sys']['files'].items()}
    if any(not p.resolve().is_relative_to(ROOT/'private') for p in files.values()):
        raise ValueError('Use isolated private media')
    if files['hdd_path'].resolve() != disk:
        raise ValueError('Prepared configuration selects a different disk')
    before = {k: receipt['disk_sha256'] if k == 'hdd_path' else digest(p)
              for k, p in files.items()}
    shutil.copy2(files['eeprom_path'], out/'eeprom.bin')
    config = config.replace(json.dumps(str(files['eeprom_path'])), json.dumps(str(out/'eeprom.bin')))
    (out/'xemu.toml').write_text(config)
    disc = ROOT/'private/test_evidence/xemu_title_reference_01/punisher.xiso.iso'
    if digest(disc) != '7955310c6987b2745d1b7e9fb45f730357247b8fee0d88251997f92a1c1ce792':
        raise ValueError('Reference disc changed')
    port = 12342
    with socket.socket() as check:
        check.bind(('127.0.0.1', port))
    command = [str(exe), '-config_path', str(out/'xemu.toml'), '-dvd_path', str(disc),
               '-snapshot', '-qmp', f'tcp:127.0.0.1:{port},server=on,wait=off']
    report = dict(command=command, exe_sha256=exe_hash, preparation=str(prepared),
                  disk_sha256=before['hdd_path'], seconds=args.seconds,
                  original_save_accepted=False, guest_memory_patched=False)
    started = time.monotonic()
    with (out/'stdout.log').open('wb') as stdout, (out/'stderr.log').open('wb') as stderr:
        process = subprocess.Popen(command, cwd=out, stdout=stdout, stderr=stderr,
                                   creationflags=subprocess.CREATE_NO_WINDOW)
        report['pid'] = process.pid
        (out/'launch.json').write_text(json.dumps(report, indent=2)+'\n')
        print(f'xemu PID {process.pid}; bounded {args.seconds}s; stop via {out / "stop.trigger"}', flush=True)
        try:
            while process.poll() is None and time.monotonic()-started < args.seconds:
                if (out/'stop.trigger').exists():
                    break
                time.sleep(.25)
        finally:
            if process.poll() is None:
                try:
                    with socket.create_connection(('127.0.0.1', port), timeout=2) as connection:
                        QMP(connection).command('quit')
                    process.wait(timeout=10)
                except (OSError, RuntimeError, subprocess.TimeoutExpired) as error:
                    report['quit_error'] = str(error)
                    process.kill()
            process.wait()
            report['exit_code'] = process.returncode
            report['elapsed_seconds'] = time.monotonic()-started
            report['source_hashes_after'] = {k: digest(p) for k, p in files.items()}
            report['reference_media_unchanged'] = report['source_hashes_after'] == before
            (out/'run.json').write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
