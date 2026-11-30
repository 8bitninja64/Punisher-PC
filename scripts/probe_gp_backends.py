"""Compare xemu's actual C and pinned JIT backends on the complete private graph."""
import argparse
import filecmp
import json
import os
from pathlib import Path
import re
import subprocess

from benchmark_checkpoint import ROOT, digest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--name', required=True)
    parser.add_argument('--prepared', type=Path, required=True)
    parser.add_argument('--reference', type=Path, required=True)
    parser.add_argument('--frames', type=int, default=5000)
    args = parser.parse_args()
    if not re.fullmatch(r'[A-Za-z0-9_]+', args.name) or not 64 <= args.frames <= 100000:
        raise ValueError('Invalid probe name/frame count')
    out = ROOT/'private/test_evidence'/args.name
    out.mkdir(exist_ok=False)
    tools = ROOT.parent/'_Tools'
    archive = tools/'dsp56300-0.1.3/dsp56300-0.1.3-x86_64-pc-windows-gnu.tar.gz'
    if digest(archive) != 'ff031c6daf89f4c2c78a5943920bf483b044e8ec805feaf1efe32c80f991b09c':
        raise ValueError('Unverified JIT release')
    package = archive.parent/'dsp56300-0.1.3-x86_64-pc-windows-gnu'
    package_receipt = json.loads((archive.parent/'receipt.json').read_text())
    for path in (package/'include/dsp56300.h', package/'lib/libdsp56300_emu_ffi.a'):
        if digest(path) != package_receipt['files'][str(path.relative_to(archive.parent))]:
            raise ValueError('JIT release file changed')
    prepared_receipt = json.loads((args.prepared/'report.json').read_text())
    for name, key in [('bootstrap.bin', 'bootstrap_sha256'), ('prepared_image.bin', 'prepared_image_sha256')]:
        if digest(args.prepared/name) != prepared_receipt[key]:
            raise ValueError('Private graph input changed')
    reference = args.reference/'gp_state_0.bin'
    if digest(reference) != prepared_receipt['reference_state_sha256']:
        raise ValueError('Original GP state changed')
    donor = ROOT/'external/xemu-reference'
    pin = 'aa54c34cae1c09410d74c69a44210a9867fe2d16'
    if subprocess.check_output(['git', '-C', str(donor), 'rev-parse', 'HEAD'], text=True).strip() != pin:
        raise ValueError('Unexpected xemu revision')
    subprocess.run(['git', '-C', str(donor), 'diff', '--exit-code', 'HEAD', '--', 'hw/xbox/mcpx/apu/dsp'], check=True)
    source = donor/'hw/xbox/mcpx/apu/dsp'
    compat = ROOT/'tools/xemu_dsp_probe/compat'
    compiler = tools/'msys64/mingw64/bin/gcc.exe'
    env = dict(os.environ, PATH=str(compiler.parent)+os.pathsep+os.environ['PATH'])
    sources = [ROOT/'tools/audio_gp_probe/main.c', ROOT/'src/audio_gp_transport.c',
               ROOT/'tools/audio_gp_probe/jit_backend_select.c',
               *[source/p for p in ('dsp.c', 'dsp_c.c', 'dsp_jit.c', 'dsp_dma.c', 'interp/dsp_cpu.c', 'interp/debug.c')]]
    base = [str(compiler), '-std=c11', '-O2', '-g', '-D_CRT_SECURE_NO_WARNINGS', '-DWIN32_LEAN_AND_MEAN',
            '-I'+str(compat), '-I'+str(source), '-I'+str(source/'interp'), '-I'+str(ROOT/'src'),
            '-I'+str(ROOT/'external/xboxrecomp/src/apu'), '-I'+str(package/'include'),
            '-include', str(compat/'qemu/osdep.h'), *map(str, sources),
            str(package/'lib/libdsp56300_emu_ffi.a'), '-lws2_32', '-lbcrypt', '-lntdll', '-luserenv', '-static-libgcc']
    inputs = [Path(__file__), ROOT/'src/audio_gp_transport.h', ROOT/'tests/test_audio_gp_transport.c',
              *[p for p in compat.rglob('*') if p.is_file()], *sources]
    report = dict(donor_commit=pin, archive_sha256=digest(archive), native_runtime_modified=False,
                  compiler=subprocess.check_output([str(compiler), '--version'], env=env, text=True),
                  source_sha256={str(p.relative_to(ROOT)):digest(p) for p in inputs}, runs=[], builds=[], transports=[])
    (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    for label, setting in [('interpreter', 0), ('jit', 1)]:
        exe = out/(label+'.exe')
        command = [*base, f'-DPROBE_USE_JIT={setting}', '-o', str(exe)]
        (out/(label+'_build_command.json')).write_text(json.dumps(command, indent=2)+'\n')
        with (out/(label+'_build.log')).open('w') as log:
            result = subprocess.run(command, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=90)
        report['builds'].append(dict(backend=label, exit_code=result.returncode))
        (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
        if result.returncode:
            print(label, 'build failed:', result.returncode)
            return 2
        transport_exe = out/(label+'_transport.exe')
        transport = [str(ROOT/'tests/test_audio_gp_transport.c') if p == str(sources[0]) else p
                     for p in base if p != str(ROOT/'src/audio_gp_transport.c')]
        command = [*transport, f'-DPROBE_USE_JIT={setting}', '-o', str(transport_exe)]
        (out/(label+'_transport_build_command.json')).write_text(json.dumps(command, indent=2)+'\n')
        with (out/(label+'_transport_build.log')).open('w') as log:
            subprocess.run(command, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=90, check=True)
        for control, flags, expected in [('normal', [], 0), ('omit_bootstrap', ['--omit-bootstrap'], 1)]:
            process = subprocess.run([str(transport_exe), *flags], env=env, capture_output=True, text=True, timeout=15)
            (out/(label+'_transport_'+control+'.log')).write_text(process.stdout+process.stderr)
            report['transports'].append(dict(backend=label, control=control, exit_code=process.returncode, expected_exit_code=expected))
            (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
            if process.returncode != expected:
                print(process.stdout+process.stderr)
                return 1
        for scenario, flags in [('impulse', []), ('noise', ['--noise'])]:
            stem = label+'_'+scenario
            state = out/(stem+'_state.bin')
            command = [str(exe), str(args.prepared.resolve()/'bootstrap.bin'), str(args.prepared.resolve()/'prepared_image.bin'),
                       str(reference.resolve()), str(state), '--frames', str(args.frames), *flags]
            process = subprocess.run(command, env=env, capture_output=True, text=True, timeout=60)
            (out/(stem+'_run.log')).write_text(process.stdout+process.stderr)
            run = dict(backend=label, scenario=scenario, exit_code=process.returncode, command=command, executable_sha256=digest(exe))
            if process.returncode == 0:
                run['execution'] = json.loads(process.stdout)
                run['artifact_sha256'] = {p.name:digest(p) for p in out.glob(stem+'_state.bin*')}
            report['runs'].append(run)
            (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
            print(stem, process.returncode, run.get('execution'))
            if process.returncode:
                print(process.stderr[-3000:])
                return 1
    report['comparisons'] = []
    for scenario in ('impulse', 'noise'):
        a, b = [r['execution'] for r in report['runs'] if r['scenario'] == scenario]
        different = {k:[a[k], b[k]] for k in a if k != 'graph_ms' and a[k] != b[k]}
        exact = {suffix:filecmp.cmp(out/('interpreter_'+scenario+'_state.bin'+suffix),
                                   out/('jit_'+scenario+'_state.bin'+suffix), shallow=False)
                 for suffix in ('', '.mix.bin', '.x.bin', '.y.bin', '.scratch.bin')}
        report['comparisons'].append(dict(scenario=scenario, differences=different, byte_comparisons=exact,
                                           speedup=a['graph_ms']/b['graph_ms']))
    (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps(report['comparisons'], indent=2))
    return 0 if all(not c['differences'] and all(c['byte_comparisons'].values()) for c in report['comparisons']) else 1


if __name__ == '__main__':
    raise SystemExit(main())
