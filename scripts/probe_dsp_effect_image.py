"""Inspect the user's private DSP effects image with the pinned SDK decoder."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[1]
PIN = 'cc9edda3a821a4204dc28783f429b88a27ade4f9'


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--name', required=True)
    parser.add_argument('--compare-crosstalk', action='store_true')
    parser.add_argument('--execute-reverb', action='store_true')
    parser.add_argument('--reverb-state', type=Path)
    parser.add_argument('--reverb-listener', type=Path, help='Matching captured 48-byte listener for SDK comparison')
    parser.add_argument('--trace', action='store_true', help='Retain up to 6000 private DSP disassembly lines')
    parser.add_argument('--image', type=Path, default=ROOT/'private/extracted/data/audio/pun_dspfx.bin')
    args = parser.parse_args()
    if args.reverb_listener and not (args.execute_reverb and args.reverb_state):
        raise ValueError('--reverb-listener requires --execute-reverb and --reverb-state')
    if not re.fullmatch(r'[A-Za-z0-9_]+', args.name):
        raise ValueError('Use a simple evidence name')
    donor = ROOT/'external/XboxXBERecomp'
    head = subprocess.check_output(['git', '-C', str(donor), 'rev-parse', 'HEAD'], text=True).strip()
    if head != PIN:
        raise ValueError('Unexpected SDK revision')
    sources = ['runtime/xdk/dsp_image.cpp', 'runtime/xdk/dsp_image.h', 'xdk/5849/layout.toml']
    subprocess.run(['git', '-C', str(donor), 'diff', '--exit-code', 'HEAD', '--', *sources], check=True)
    before = sha(args.image)
    out = ROOT/'private/test_evidence'/args.name
    out.mkdir(exist_ok=False)
    probe = ROOT/'tools/dsp_effect_probe'
    exe = out/'dsp_effect_probe.exe'
    compiler = Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/x64/bin/clang++.exe')
    xemu = ROOT/'external/xemu-reference'
    xemu_pin = 'aa54c34cae1c09410d74c69a44210a9867fe2d16'
    if subprocess.check_output(['git', '-C', str(xemu), 'rev-parse', 'HEAD'], text=True).strip() != xemu_pin:
        raise ValueError('Unexpected xemu revision')
    subtree = 'hw/xbox/mcpx/apu/dsp'
    subprocess.run(['git', '-C', str(xemu), 'diff', '--exit-code', 'HEAD', '--', subtree], check=True)
    interp = xemu/subtree/'interp'
    compat = ROOT/'tools/xemu_dsp_probe/compat'
    objects = []
    commands = []
    build_text = ''
    for source in (probe/'reference.c', interp/'dsp_cpu.c', interp/'debug.c',
                   interp.parent/'dsp.c', interp.parent/'dsp_c.c', interp.parent/'dsp_dma.c',
                   ROOT/'tools/xemu_dsp_probe/c_backend_only.c', ROOT/'src/audio_crosstalk.c'):
        obj = out/(source.stem+'.obj')
        compile_c = [str(compiler.with_name('clang.exe')), '-std=c11', '-O2', '-g', '-D_CRT_SECURE_NO_WARNINGS',
                     '-I'+str(compat), '-I'+str(interp), '-I'+str(interp.parent),
                     '-include', str(compat/'qemu/osdep.h'), '-c', str(source), '-o', str(obj)]
        if args.trace:
            compile_c.append('-DPROBE_DSP_TRACE=1')
        commands.append(compile_c)
        built = subprocess.run(compile_c, capture_output=True, text=True, timeout=60)
        build_text += built.stdout+built.stderr
        (out/'build.log').write_text(build_text)
        if built.returncode:
            print(build_text)
            return built.returncode
        objects.append(str(obj))
    command = [str(compiler), '-std=c++17', '-O2', '-g', '-D_CRT_SECURE_NO_WARNINGS',
               '-I'+str(probe/'compat'), '-I'+str(donor/'runtime'), '-I'+str(ROOT/'src'), str(probe/'main.cpp'), *objects, '-o', str(exe)]
    commands.append(command)
    (out/'command.json').write_text(json.dumps(commands, indent=2)+'\n')
    built = subprocess.run(command, capture_output=True, text=True, timeout=60)
    (out/'build.log').write_text(build_text+built.stdout+built.stderr)
    if built.returncode:
        print(built.stdout+built.stderr)
        return built.returncode
    run_args = [str(exe), str(args.image), str(out)]
    if args.compare_crosstalk:
        run_args.append('--compare-crosstalk')
    if args.execute_reverb:
        run_args.append('--execute-reverb')
    if args.reverb_state:
        if not args.execute_reverb:
            raise ValueError('--reverb-state requires --execute-reverb')
        run_args.extend(['--reverb-state', str(args.reverb_state.resolve())])
    if args.reverb_listener:
        run_args.extend(['--reverb-listener', str(args.reverb_listener.resolve())])
    (out/'run_command.json').write_text(json.dumps(run_args, indent=2)+'\n')
    result = subprocess.run(run_args, capture_output=True, text=True, timeout=30)
    (out/'run.log').write_text(result.stdout+result.stderr)
    (out/'run.json').write_text(json.dumps(dict(exit_code=result.returncode, image_unchanged=sha(args.image)==before), indent=2)+'\n')
    if result.returncode:
        print(result.stdout[-1000:]+result.stderr[-2000:])
        return result.returncode
    report = json.loads(result.stdout)
    report.update(sdk_commit=head, xemu_commit=xemu_pin, image_sha256=before, image_unchanged=sha(args.image)==before,
                  game_runtime_modified=False, executable_sha256=sha(exe),
                  source_sha256={p:sha(donor/p) for p in sources},
                  artifact_sha256={p.name:sha(p) for p in sorted(out.glob('*.bin'))})
    report['probe_sha256'] = {str(p.relative_to(ROOT)):sha(p) for p in sorted(probe.rglob('*')) if p.is_file()}
    report['reference_sha256'] = {str(p.relative_to(xemu)):sha(p) for p in sorted((xemu/subtree).rglob('*')) if p.is_file()}
    report['component_sha256'] = {str(p.relative_to(ROOT)):sha(p) for p in (ROOT/'src/audio_crosstalk.c', ROOT/'src/audio_crosstalk.h')}
    report['compat_sha256'] = {str(p.relative_to(ROOT)):sha(p) for p in sorted(compat.rglob('*')) if p.is_file()}
    if args.compare_crosstalk:
        report['crosstalk_comparison'] = json.loads((out/'crosstalk_comparison.json').read_text())
        control = out/'bypass_integer'
        control.mkdir()
        disabled = subprocess.run([str(exe), str(args.image), str(control), '--compare-crosstalk', '--bypass-integer'], capture_output=True, text=True, timeout=10)
        (control/'run.log').write_text(disabled.stdout+disabled.stderr)
        comparisons = json.loads((control/'crosstalk_comparison.json').read_text())
        differences = sum(c['integer_differing_samples'] + c['integer_state_differences'] for c in comparisons['cases'])
        report['negative_control'] = dict(exit_code=disabled.returncode, differences=differences)
        if disabled.returncode != 2 or differences == 0:
            raise RuntimeError('Bypassed candidate did not fail the comparison as expected')
    if args.execute_reverb:
        report['reverb_execution'] = json.loads((out/'reverb_execution.json').read_text())
        if args.reverb_state:
            report['reverb_state_sha256'] = sha(args.reverb_state)
        if args.reverb_listener:
            report['reverb_listener_sha256'] = sha(args.reverb_listener)
            report['reverb_comparison'] = json.loads((out/'reverb_comparison.json').read_text())
    (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps({k:report[k] for k in ('image_unchanged', 'effect_count')}, indent=2))
    if args.compare_crosstalk:
        print(json.dumps(report['crosstalk_comparison'], indent=2))
        print(json.dumps(report['negative_control']))
    if args.execute_reverb:
        print(json.dumps(report['reverb_execution'], indent=2))
        if args.reverb_listener:
            print(json.dumps(report['reverb_comparison'], indent=2))
    return 0 if report['image_unchanged'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
