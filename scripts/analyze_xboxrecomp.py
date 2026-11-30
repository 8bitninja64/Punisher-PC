"""Run the pinned XboxRecomp analysis pipeline with private, explicit paths."""
from pathlib import Path
import argparse
import subprocess
import sys
import os
import hashlib
import json

ROOT = Path(__file__).resolve().parents[1]
SDK = ROOT / 'external/xboxrecomp'
XBE = ROOT / 'private/extracted/default.xbe'
OUT = ROOT / 'private/analysis/xboxrecomp'
LOG = ROOT / 'private/test_evidence'

def run(name, module, *args, timeout=None):
    LOG.mkdir(parents=True, exist_ok=True)
    command = [sys.executable, '-m', module, str(XBE), *map(str, args)]
    print(name, flush=True)
    with (LOG / (name + '.log')).open('w', encoding='utf-8') as stream:
        stream.write(repr(command) + '\n')
        stream.flush()
        subprocess.run(command, cwd=SDK, stdout=stream, stderr=subprocess.STDOUT,
                       env={**os.environ, 'PYTHONIOENCODING': 'utf-8'}, check=True, timeout=timeout)

def generate():
    directory = ROOT / 'private/generated/xboxrecomp'
    # The upstream generator rewrites every file. Preserve build dependencies
    # only when the full contents are identical, never for changed source files.
    before = {p: (hashlib.sha256(p.read_bytes()).hexdigest(), p.stat())
              for p in directory.glob('*') if p.is_file()}
    try:
        run('recomp', 'tools.recomp', '--all', '--split', '100',
            '--disasm-dir', OUT / 'disasm', '--func-id-dir', OUT / 'func_id',
            '--abi-dir', OUT / 'abi', '--gen-dir', directory,
            '--exclude-manual', ROOT / 'src/probe_audio_capture.c', timeout=600)
    finally:
        unchanged, changed = [], []
        for path in directory.glob('*'):
            if not path.is_file():
                continue
            old = before.get(path)
            if old and hashlib.sha256(path.read_bytes()).hexdigest() == old[0]:
                os.utime(path, ns=(old[1].st_atime_ns, old[1].st_mtime_ns))
                unchanged.append(path.name)
            else:
                changed.append(path.name)
        LOG.mkdir(parents=True, exist_ok=True)
        (LOG/'recomp_file_changes.json').write_text(json.dumps(dict(
            unchanged=sorted(unchanged), changed=sorted(changed),
            removed=sorted(p.name for p in before if not p.exists())), indent=2)+'\n')

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--generate', action='store_true')
    ap.add_argument('--generate-only', action='store_true',
                    help='Reuse existing private analysis and regenerate supported hooks')
    args = ap.parse_args()
    if args.generate_only:
        generate()
        return
    run('xbe_parser', 'tools.xbe_parser', '--json', XBE.with_name('default_analysis.json'))
    run('disasm', 'tools.disasm', '-o', OUT / 'disasm', '-v',
        '--seed-functions', ROOT / 'config/observed_functions.json')
    run('func_id', 'tools.func_id', '--functions', OUT / 'disasm/functions.json',
        '--strings', OUT / 'disasm/strings.json', '--xrefs', OUT / 'disasm/xrefs.json',
        '--output', OUT / 'func_id', '-v')
    run('abi', 'tools.abi_analysis', '--disasm-dir', OUT / 'disasm',
        '--func-id-dir', OUT / 'func_id', '--output-dir', OUT / 'abi', '-v')
    if args.generate:
        generate()

if __name__ == '__main__':
    main()
