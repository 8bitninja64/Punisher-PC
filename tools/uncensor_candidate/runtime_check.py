"""Runtime check of the env-kill colour switch on a cloned save fixture.

Usage: python tools/uncensor_candidate/runtime_check.py <evidence_dir> [--seconds N]

For each mode (colour, retail, invalid) it clones the checkpoint fixture,
launches the candidate with the launcher's exact settings (window scale 1),
waits for the layout-init "mapped ... (offset +N)" line, then reads guest VA
0x0038E3C8 from the live process with ReadProcessMemory at several times and
stops the process. Read-only on the game; never touches user play saves.
"""
from pathlib import Path
import argparse, ctypes, ctypes.wintypes as wt, json, re, shutil, subprocess, sys, time

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts'))
from benchmark_checkpoint import FIXTURE, inventory  # noqa: E402

VA = 0x0038E3C8
k32 = ctypes.WinDLL('kernel32', use_last_error=True)
k32.OpenProcess.restype = wt.HANDLE
k32.ReadProcessMemory.argtypes = [wt.HANDLE, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_size_t, ctypes.POINTER(ctypes.c_size_t)]


def read_byte(pid, address):
    h = k32.OpenProcess(0x0010 | 0x0400, False, pid)
    if not h:
        return None
    try:
        b = ctypes.c_ubyte()
        n = ctypes.c_size_t()
        if not k32.ReadProcessMemory(h, ctypes.c_void_p(address), ctypes.byref(b), 1, ctypes.byref(n)):
            return None
        return b.value
    finally:
        k32.CloseHandle(h)


def run(evidence, mode, value, seconds, base_env, extra=None):
    out = evidence / 'runtime' / mode
    out.mkdir(parents=True, exist_ok=False)
    saves = out / 'saves'
    shutil.copytree(FIXTURE, saves)
    env = dict(base_env)
    env['PUNISHER_SAVE_DIR'] = str(saves)
    env['RECOMP_FB_WINDOW_SCALE'] = '1'
    env['PUNISHER_CRASH_DUMP'] = str(out / 'crash.dmp')
    if value is None:
        env.pop('PUNISHER_ENV_KILL_COLOR', None)
    else:
        env['PUNISHER_ENV_KILL_COLOR'] = value
    env.pop('PUNISHER_ASSET_OVERLAY', None)
    env.update(extra or {})
    exe = evidence / 'native' / 'punisher_probe.exe'
    log_path = out / 'game.log'
    result = dict(mode=mode, value=value, samples=[])
    with log_path.open('w') as log:
        p = subprocess.Popen([str(exe)], cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT)
        offset = None
        start = time.monotonic()
        try:
            while time.monotonic() - start < seconds:
                if p.poll() is not None:
                    break
                if offset is None:
                    # Layout-init line stays intact; the stdout "Offset:" line can interleave.
                    m = re.search(r'xbox_MemoryLayoutInit: mapped \d+ KB at 0x[0-9A-Fa-f]+ \(offset \+(\d+) from Xbox base\)',
                                  log_path.read_text(errors='replace'))
                    if m:
                        offset = int(m.group(1))
                elif not result['samples'] or time.monotonic() - result['samples'][-1]['t'] - start >= 10:
                    result['samples'].append(dict(t=round(time.monotonic() - start, 2), byte=read_byte(p.pid, offset + VA)))
                time.sleep(0.25)
        finally:
            result['exited_by_itself'] = p.poll() is not None
            if p.poll() is None:
                p.terminate()
            result['exit_code'] = p.wait(timeout=10)
    text = log_path.read_text(errors='replace')
    result['offset'] = offset
    result['uncensor_lines'] = [l for l in text.splitlines() if '[UNCENSOR]' in l]
    result['fault_lines'] = [l for l in text.splitlines() if re.search(r'\[(CRASH|UNRESOLVED|UNIMPL)', l)][:20]
    result['log_lines'] = len(text.splitlines())
    shutil.rmtree(saves)
    return result


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('evidence', type=Path)
    ap.add_argument('--seconds', type=float, default=45)
    a = ap.parse_args()
    evidence = a.evidence.resolve()
    assert evidence.is_relative_to(ROOT / 'private/test_evidence')
    check = subprocess.run([sys.executable, str(evidence / 'play_candidate.py'), '--check'],
                           cwd=ROOT, capture_output=True, text=True, check=True)
    settings = json.loads(check.stdout)['settings']
    base_env = {k: v for k, v in __import__('os').environ.items() if not k.startswith(('RECOMP_', 'PUNISHER_'))}
    base_env.update(settings)
    expected = json.loads(FIXTURE.with_suffix('.json').read_text())
    assert inventory(FIXTURE) == expected
    results = [run(evidence, 'colour', '1', a.seconds, base_env),
               run(evidence, 'retail', None, a.seconds, base_env),
               run(evidence, 'invalid', 'yes', 15, base_env)]
    c, r, i = results
    gates = {
        'colour_logged_applied': any('applied' in l for l in c['uncensor_lines']),
        'colour_byte_zero_all_samples': bool(c['samples']) and all(s['byte'] == 0 for s in c['samples']),
        'retail_logged_retail': any('retail' in l for l in r['uncensor_lines']),
        'retail_byte_one_all_samples': bool(r['samples']) and all(s['byte'] == 1 for s in r['samples']),
        'invalid_exit_91': i['exit_code'] == 91 and any('refused' in l for l in i['uncensor_lines']),
        'no_fault_lines': not c['fault_lines'] and not r['fault_lines'],
        'fixture_unchanged': inventory(FIXTURE) == expected,
    }
    report = dict(results=results, gates=gates, passed=all(gates.values()))
    (evidence / 'runtime' / 'report.json').write_text(json.dumps(report, indent=2))
    print(json.dumps(gates, indent=2))
    print('PASS' if report['passed'] else 'FAIL')
    return 0 if report['passed'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
