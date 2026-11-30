"""Compile an isolated pinned xemu interpreter and run synthetic DSP programs."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
PIN = 'aa54c34cae1c09410d74c69a44210a9867fe2d16'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--name', default='xemu_dsp_core_01')
    parser.add_argument('--compiler', type=Path, default=Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/x64/bin/clang.exe'))
    args = parser.parse_args()
    if not re.fullmatch(r'[A-Za-z0-9_]+', args.name):
        raise ValueError('Use a simple evidence name')
    donor = ROOT/'external/xemu-reference'
    head = subprocess.check_output(['git', '-C', str(donor), 'rev-parse', 'HEAD'], text=True).strip()
    if head != PIN:
        raise ValueError('Unexpected xemu reference revision')
    subtree = 'hw/xbox/mcpx/apu/dsp'
    subprocess.run(['git', '-C', str(donor), 'diff', '--exit-code', 'HEAD', '--', subtree], check=True)
    source = donor/subtree/'interp'
    probe = ROOT/'tools/xemu_dsp_probe'
    output = ROOT/'private/test_evidence'/args.name
    output.mkdir(exist_ok=False)
    exe = output/'dsp_probe.exe'
    command = [str(args.compiler), '-std=c11', '-O2', '-g', '-D_CRT_SECURE_NO_WARNINGS',
               '-I'+str(probe/'compat'), '-I'+str(source), '-I'+str(source.parent),
               '-include', str(probe/'compat/qemu/osdep.h'), str(probe/'main.c'),
               str(probe/'dma.c'), str(source.parent/'dsp_dma.c'),
               str(probe/'transport.c'), str(probe/'c_backend_only.c'),
               str(source.parent/'dsp.c'), str(source.parent/'dsp_c.c'),
               str(source/'dsp_cpu.c'), str(source/'debug.c'), '-o', str(exe)]
    build = subprocess.run(command, capture_output=True, text=True, timeout=60)
    (output/'build.log').write_text(build.stdout + build.stderr)
    (output/'command.json').write_text(json.dumps(command, indent=2)+'\n')
    if build.returncode:
        print(build.stdout + build.stderr)
        return build.returncode
    runs = []
    for control in (None, '--no-execute', '--no-dma', '--no-bootstrap'):
        result = subprocess.run([str(exe)] + ([control] if control else []),
                                capture_output=True, text=True, timeout=10)
        runs.append(dict(control=control, exit_code=result.returncode, stdout=result.stdout, stderr=result.stderr))
    report = dict(reference_commit=head, standalone=True, game_runtime_modified=False,
                  executable_sha256=hashlib.sha256(exe.read_bytes()).hexdigest(), runs=runs,
                  probe_sha256={str(p.relative_to(ROOT)):hashlib.sha256(p.read_bytes()).hexdigest()
                                for p in sorted(probe.rglob('*')) if p.is_file()},
                  source_sha256={str(p.relative_to(donor)):hashlib.sha256(p.read_bytes()).hexdigest()
                                 for p in sorted((donor/subtree).rglob('*')) if p.is_file()})
    (output/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    for run in runs:
        print(f"{run['control'] or 'normal'}: exit {run['exit_code']}")
        print('\n'.join(line for line in run['stdout'].splitlines() if line.startswith('DSP ')))
        if run['stderr']:
            print(run['stderr'])
    return 0 if [run['exit_code'] for run in runs] == [0, 1, 1, 1] else 1


if __name__ == '__main__':
    raise SystemExit(main())
