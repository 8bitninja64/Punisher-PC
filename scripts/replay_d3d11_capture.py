"""Replay an existing private RenderDoc capture without another game launch."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import time

ROOT = Path(__file__).resolve().parents[1]


def digest(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f, 'sha256').hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--qrenderdoc', type=Path, required=True)
    parser.add_argument('--capture', type=Path, required=True)
    parser.add_argument('--name', required=True)
    parser.add_argument('--replace-pixel-shader', type=Path, help='Project HLSL compiled as ps_main and substituted offline')
    parser.add_argument('--compare-pixels', type=Path, help='Optional exact raw BGRA reference for the final target')
    args = parser.parse_args()
    if not re.fullmatch(r'[a-zA-Z0-9_]+', args.name):
        raise ValueError('Invalid run name')
    capture = args.capture.resolve(strict=True)
    if not capture.is_relative_to(ROOT / 'private'):
        raise ValueError('Capture must remain private')
    folder = ROOT / 'private/test_evidence' / args.name
    folder.mkdir(exist_ok=False)
    exe = args.qrenderdoc.resolve(strict=True)
    config = folder / 'config.json'
    report_path = folder / 'replay.json'
    settings = dict(capture=str(capture), output=str(report_path))
    if args.replace_pixel_shader:
        settings['replace_pixel_shader'] = str(args.replace_pixel_shader.resolve(strict=True))
    config.write_text(json.dumps(settings))
    env = os.environ.copy()
    env['PUNISHER_REPLAY_CONFIG'] = str(config)
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = 0
    started = time.monotonic()
    with (folder / 'replay.log').open('w') as log:
        result = subprocess.run([str(exe), '--python', str(ROOT / 'tools/renderdoc_replay.py')],
            env=env, stdout=log, stderr=subprocess.STDOUT, startupinfo=startup,
            creationflags=subprocess.CREATE_NO_WINDOW, timeout=60)
    if result.returncode or not report_path.is_file():
        raise RuntimeError('RenderDoc did not produce a replay report')
    report = json.loads(report_path.read_text())
    if 'error' in report:
        raise RuntimeError(report['error'])
    if not report['draws']:
        raise RuntimeError('Capture contains no draws')
    report.update(capture_sha256=digest(capture), executable_sha256=digest(exe),
                  replay_script_sha256=digest(ROOT / 'tools/renderdoc_replay.py'),
                  elapsed_seconds=time.monotonic() - started,
                  scope='Offline GPU replay counters; not host or game frame time.')
    if args.replace_pixel_shader:
        report['replacement_source_sha256'] = digest(args.replace_pixel_shader)
    if args.compare_pixels:
        pixels = Path(report['final_draw_target']['path'])
        report['reference_pixels_sha256'] = digest(args.compare_pixels)
        report['pixels_sha256'] = digest(pixels)
        report['pixels_equal'] = pixels.read_bytes() == args.compare_pixels.read_bytes()
    report['gpu_duration_ms'] = 1000 * sum(a['counters'].get('GPU Duration', 0) for a in report['actions'])
    report_path.write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k not in ('actions', 'serialized_calls')}, indent=2))
    if report.get('pixels_equal') is False:
        raise RuntimeError('Replay pixels differ from reference')


if __name__ == '__main__':
    main()
