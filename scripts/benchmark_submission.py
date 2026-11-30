"""Compare actual renderers on identical synthetic work, without starting a game.

Timings describe synthetic GPU submission with eager CPU-visible completion,
not game FPS or the opt-in production deferred-readback policy.
"""
import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import re
import statistics
import struct
import subprocess
import time

ROOT = Path(__file__).resolve().parents[1]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--name', required=True)
    parser.add_argument('--rounds', type=int, default=3)
    parser.add_argument('--sdk-first', action='store_true')
    parser.add_argument('--compare', choices=('sdk', 'upload-ring', 'completion-queue', 'constant-cache', 'packed-inputs', 'geometry-cache', 'resident-ring', 'upload-order', 'upload-size'), default='sdk')
    args = parser.parse_args()
    if not re.fullmatch(r'[a-zA-Z0-9_-]+', args.name) or not 1 <= args.rounds <= 6:
        parser.error('safe evidence name and 1..6 rounds required')
    out = ROOT / 'private/test_evidence' / args.name
    out.mkdir(exist_ok=False)
    executables = {
        'd3d11': ROOT / 'build/native/RelWithDebInfo/test_renderer.exe',
        'sdk_d3d12_exact': ROOT / 'build/sdk_clang/Release/sdk_gpu_probe.exe',
    }
    if args.compare == 'upload-ring':
        executables = {'d3d11': executables['d3d11'], 'd3d11_upload_ring': executables['d3d11']}
    if args.compare == 'constant-cache':
        executables = {'d3d11': executables['d3d11'], 'd3d11_constant_cache': executables['d3d11']}
    if args.compare == 'packed-inputs':
        executables = {'d3d11_resident': executables['d3d11'], 'd3d11_packed': executables['d3d11']}
    if args.compare == 'geometry-cache':
        executables = {'d3d11_resident': executables['d3d11'], 'd3d11_geometry_cache': executables['d3d11']}
    if args.compare == 'resident-ring':
        executables = {'d3d11_resident': executables['d3d11'], 'd3d11_resident_ring': executables['d3d11']}
    if args.compare == 'upload-order':
        executables = {'d3d11_ordinary_stream': executables['d3d11'], 'd3d11_unbound_upload': executables['d3d11']}
    if args.compare == 'upload-size':
        executables = {'d3d11_unbound_upload': executables['d3d11'], 'd3d11_sized_uploads': executables['d3d11']}
    resident_workload = args.compare in ('packed-inputs', 'geometry-cache', 'resident-ring')
    streaming_workload = args.compare in ('upload-order', 'upload-size')
    if args.compare == 'completion-queue':
        alias_exe = ROOT / 'build/native/RelWithDebInfo/test_resource_alias.exe'
        executables = {'d3d11_deferred': alias_exe, 'd3d11_queued': alias_exe}
    report = dict(workload='synthetic_pretransformed_submission', game_fps=False,
                  completion='eager CPU-visible target readback on both backends',
                  git_head=subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip(),
                  executables={key: dict(path=str(path), sha256=digest(path)) for key, path in executables.items()},
                  runs=[], pixel_equivalent=True)
    if args.compare == 'completion-queue':
        report['completion'] = '32 real GPU events/frame; reference waits each, candidate queues; both read back each frame'
    if resident_workload:
        report['workload'] = 'synthetic_resident_submission_512_draws_384_unique_vertices_768_indices'
    if streaming_workload:
        report['workload'] = 'synthetic_ordinary_submission_128_draws_552_vertices'
    source_names = subprocess.check_output(['git', 'ls-files', '--cached', '--others', '--exclude-standard', '--',
        'tests', 'tools', 'src', 'scripts', 'patches', 'dependencies.json', 'CMakeLists.txt'], cwd=ROOT, text=True).splitlines()
    report['source_hashes'] = {name: digest(ROOT/name) for name in sorted(set(source_names)) if (ROOT/name).is_file()}
    env = {key: value for key, value in os.environ.items() if not key.startswith(('PUNISHER_', 'RECOMP_', 'XBE_'))}
    expected_pixels = None
    expected_adapter = None
    try:
        for pair in range(args.rounds):
            order = list(executables)
            if bool(pair % 2) != args.sdk_first:
                order.reverse()
            for name in order:
                label = f'{pair+1:02d}_{name}'
                pixel_file = out / (label+'.bgra')
                log_file = out / (label+'.log')
                begin = time.monotonic()
                run_env = env.copy()
                if name in ('d3d11_upload_ring', 'd3d11_resident_ring'):
                    run_env['PUNISHER_VERTEX_UPLOAD_RING'] = '1'
                if name == 'd3d11_queued':
                    run_env['PUNISHER_QUEUED_COMPLETION'] = '1'
                if name == 'd3d11_constant_cache':
                    run_env['PUNISHER_CONSTANT_UPLOAD_CACHE'] = '1'
                if name == 'd3d11_packed':
                    run_env['PUNISHER_PACKED_INPUTS'] = '1'
                if name == 'd3d11_geometry_cache':
                    run_env['PUNISHER_GEOMETRY_CACHE'] = '1'
                if name == 'd3d11_unbound_upload':
                    run_env['PUNISHER_UNBOUND_UPLOAD'] = '1'
                if name == 'd3d11_sized_uploads':
                    run_env['PUNISHER_SIZED_UPLOADS'] = '1'
                with log_file.open('w') as log:
                    command = '--queued-submission' if args.compare == 'completion-queue' else '--submission'
                    if resident_workload:
                        command = '--resident-submission'
                    if streaming_workload:
                        command = '--ordinary-streaming-submission'
                    run = subprocess.run([str(executables[name]), command, str(pixel_file)], cwd=ROOT,
                        env=run_env, stdout=log, stderr=subprocess.STDOUT, timeout=60,
                        creationflags=subprocess.CREATE_NO_WINDOW)
                text = log_file.read_text(errors='replace')
                row = dict(backend=name, pair=pair+1, exit_code=run.returncode,
                           elapsed_seconds=time.monotonic()-begin,
                           adapter_lines=[line for line in text.splitlines() if 'adapter' in line.lower() or (line.startswith('[D3D11] ') and ' feature ' in line)])
                report['runs'].append(row)
                if run.returncode:
                    raise ValueError(f'{label} failed; inspect {log_file}')
                records = [line.removeprefix('[SUBMISSION] ') for line in text.splitlines() if line.startswith('[SUBMISSION] ')]
                if len(records) != 1:
                    raise ValueError('Missing or duplicate workload result')
                row.update(json.loads(records[0]))
                uploads = [line.removeprefix('[UPLOAD] ') for line in text.splitlines() if line.startswith('[UPLOAD] ')]
                if uploads:
                    row['uploads'] = json.loads(uploads[0])
                constants = [line.removeprefix('[CONSTANT] ') for line in text.splitlines() if line.startswith('[CONSTANT] ')]
                if constants:
                    row['constant_uploads'] = json.loads(constants[0])
                geometry = [line.removeprefix('[GEOMETRY] ') for line in text.splitlines() if line.startswith('[GEOMETRY] ')]
                if geometry:
                    row['geometry_cache'] = json.loads(geometry[0])
                if row['backend'] != name or row['frames'] != 12 or len(row['frame_ms']) != 12:
                    raise ValueError('Unexpected workload contract')
                expected_draws = 128 if streaming_workload else 512 if resident_workload else 5120
                if row['draws_per_frame'] != expected_draws or row['completions_per_frame'] != 32 or row['texture_bytes'] != 65536:
                    raise ValueError('Different submission workload')
                if any(not isinstance(t, (int, float)) or not math.isfinite(t) or t <= 0 for t in row['frame_ms']):
                    raise ValueError('Invalid frame duration')
                adapter = next((line.removeprefix('D3D12 adapter: ') for line in row['adapter_lines'] if line.startswith('D3D12 adapter: ')), None)
                if adapter is None:
                    adapter = next((line.removeprefix('[D3D11] ').rsplit(' feature ', 1)[0] for line in row['adapter_lines'] if line.startswith('[D3D11] ')), None)
                if not adapter:
                    raise ValueError('Renderer adapter not reported')
                row['adapter'] = adapter
                if expected_adapter is None:
                    expected_adapter = adapter
                if adapter != expected_adapter:
                    raise ValueError('Different GPU adapters; timing comparison rejected')
                pixels = pixel_file.read_bytes()
                if len(pixels) != 64*64*4:
                    raise ValueError('Incomplete output pixels')
                if struct.unpack_from('<I', pixels, (12*64+12)*4)[0] != 0xFF40A0C0 or struct.unpack_from('<I', pixels, (60*64+60)*4)[0] != 0xFF102030:
                    raise ValueError('Expected textured triangle/background missing')
                row['pixels_sha256'] = digest(pixel_file)
                if expected_pixels is None:
                    expected_pixels = pixels
                row['pixel_bytes_different'] = sum(a != b for a, b in zip(expected_pixels, pixels))
                report['pixel_equivalent'] &= row['pixel_bytes_different'] == 0
                row['median_ms'] = statistics.median(row['frame_ms'])
                print(json.dumps({key: row[key] for key in ('backend', 'pair', 'median_ms', 'pixel_bytes_different')}), flush=True)
            if not report['pixel_equivalent']:
                raise ValueError('Pixel mismatch; do not compare speed before resolving it')
        report['median_ms'] = {name: statistics.median([t for row in report['runs'] if row['backend'] == name for t in row['frame_ms']]) for name in executables}
    except Exception as error:
        report['error'] = str(error)
    (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps({key: report[key] for key in ('pixel_equivalent', 'median_ms', 'error') if key in report}, indent=2))
    return int('error' in report)


if __name__ == '__main__':
    raise SystemExit(main())
