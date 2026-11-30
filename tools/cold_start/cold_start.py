"""Cold-start timing: launch the normal executable with the launcher's settings, an
empty (or given) shader cache and a scratch copy of the benchmark fixture saves, and
time-stamp every log line from process start. Never touches the player's saves.

    python tools/cold_start/cold_start.py --out DIR [--seconds 40] [--cache DIR]
        [--set NAME=VALUE ...]
Writes DIR/log.txt (ms<TAB>line) and DIR/summary.json."""
import argparse
import json
import os
import shutil
import subprocess
import sys
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--seconds', type=float, default=40)
    ap.add_argument('--cache', type=Path, help='shader cache folder (default: a fresh empty one)')
    ap.add_argument('--set', action='append', default=[])
    a = ap.parse_args()
    check = json.loads(subprocess.run([sys.executable, str(ROOT / 'scripts/play_native.py'), '--check'],
                                      cwd=ROOT, capture_output=True, text=True, check=True).stdout)
    out = a.out.resolve()
    if out.exists():
        shutil.rmtree(out)
    out.mkdir(parents=True)
    saves = out / 'saves'
    if check.get('fixture'):
        shutil.copytree(Path(check['fixture']), saves)
    else:
        saves.mkdir()  # a fresh install: the game starts an empty profile
    cache = a.cache.resolve() if a.cache else out / 'shader_cache'
    cache.mkdir(parents=True, exist_ok=True)
    env = dict(os.environ)
    env.update(check['settings'])
    env['PUNISHER_SAVE_DIR'] = str(saves)
    env['PUNISHER_SHADER_CACHE'] = str(cache)
    env.setdefault('RECOMP_WINDOW_SCALE', '1')
    for item in a.set:
        name, _, value = item.partition('=')
        env[name] = value
    lines = []
    start = time.perf_counter()
    proc = subprocess.Popen([check['executable']], cwd=ROOT, env=env, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, creationflags=subprocess.CREATE_NO_WINDOW)

    def reader():
        for raw in proc.stdout:
            lines.append(((time.perf_counter() - start) * 1000, raw.decode('utf-8', 'replace').rstrip()))
    t = threading.Thread(target=reader, daemon=True)
    t.start()
    try:
        proc.wait(timeout=a.seconds)
    except subprocess.TimeoutExpired:
        proc.kill()
        proc.wait()
    t.join(5)
    with open(out / 'log.txt', 'w', encoding='utf-8') as f:
        for ms, line in lines:
            f.write(f'{ms:.0f}\t{line}\n')

    def first(text):
        return next((ms for ms, line in lines if text in line), None)
    summary = {
        'device_ms': first('[D3D11] '),
        'startup_ready_ms': first('[SHADER CACHE] startup shaders ready'),
        'fixed_ready_ms': first('[D3D11 FIXED] program ready'),
        'exit_code': proc.returncode,
        'cache_report': next((line for _, line in reversed(lines) if '[SHADER CACHE] hits=' in line), None),
        'faults': sum('FAULT' in line for _, line in lines),
        'lines': len(lines),
    }
    (out / 'summary.json').write_text(json.dumps(summary, indent=1))
    shutil.rmtree(saves, ignore_errors=True)
    print(json.dumps(summary))


if __name__ == '__main__':
    main()
