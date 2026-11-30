"""Automated check of the live widescreen toggle on the normal build.

Usage: python tools/uncensor_candidate/widescreen_check.py <private/test_evidence/NEW_DIR> [--exe PATH]

Runs the executable with scripts/play_native.py's default settings (widescreen on)
on a cloned checkpoint fixture (window scale 1), then:
  t=45 s  capture; the game's projection aspect float at 0x00BA7B9C must hold its
          own widescreen value (640/480*0.5625 = 0.75)
  F1, W   capture; the float must be the game's 4:3 value (640/480*0.75 = 1.0)
          and the log must say "widescreen off"
  W       capture; back to 0.75, log "widescreen on"
  F1      closes the menu; capture.
Window messages are posted to the game window only.
"""
from pathlib import Path
import argparse, json, os, re, shutil, struct, subprocess, sys, time
import ctypes

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(Path(__file__).resolve().parent)]
from runtime_check import FIXTURE, inventory  # noqa: E402
import fresh_boot_check as fb  # noqa: E402
from f1_menu_check import key, VK_F1  # noqa: E402

ASPECT_VA = 0x00BA7B9C
k32 = ctypes.WinDLL('kernel32', use_last_error=True)


def read_float(pid, address):
    h = k32.OpenProcess(0x0010 | 0x0400, False, pid)
    if not h:
        return None
    try:
        buf = ctypes.create_string_buffer(4)
        n = ctypes.c_size_t()
        if not k32.ReadProcessMemory(h, ctypes.c_void_p(address), buf, 4, ctypes.byref(n)):
            return None
        return struct.unpack('<f', buf.raw)[0]
    finally:
        k32.CloseHandle(h)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('evidence', type=Path)
    ap.add_argument('--exe', type=Path, default=ROOT / 'build/native/RelWithDebInfo/punisher_probe.exe')
    a = ap.parse_args()
    ev = a.evidence.resolve()
    assert ev.is_relative_to(ROOT / 'private/test_evidence')
    ev.mkdir(parents=True, exist_ok=True)
    settings = json.loads(subprocess.run([sys.executable, 'scripts/play_native.py', '--check'], cwd=ROOT,
                                         capture_output=True, text=True, check=True).stdout)['settings']
    env = {k: v for k, v in os.environ.items() if not k.startswith(('RECOMP_', 'PUNISHER_'))}
    env.update(settings)
    saves = ev / 'saves'
    if saves.exists():
        shutil.rmtree(saves)
    expected = json.loads(FIXTURE.with_suffix('.json').read_text())
    shutil.copytree(FIXTURE, saves)
    env.update(PUNISHER_SAVE_DIR=str(saves), RECOMP_FB_WINDOW_SCALE='1', RECOMP_WINDOW_SCALE='1',
               PUNISHER_CRASH_DUMP=str(ev / 'crash.dmp'))
    log_path = ev / 'game.log'
    shots, samples = [], {}
    with log_path.open('w') as log:
        p = subprocess.Popen([str(a.exe)], cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT)
        t0 = time.monotonic()
        offset = None

        def wait(t):
            nonlocal offset
            while time.monotonic() - t0 < t and p.poll() is None:
                if offset is None:
                    m = re.search(r'\(offset \+(\d+) from Xbox base\)', log_path.read_text(errors='replace'))
                    if m:
                        offset = int(m.group(1))
                time.sleep(0.25)

        def shot(name):
            h = fb.find_window(p.pid)
            if h:
                f = ev / f'{name}.bmp'
                shots.append(dict(name=name, ok=fb.capture(h, f)))
            return h

        def aspect():
            return read_float(p.pid, offset + ASPECT_VA) if offset else None
        try:
            wait(45); h = shot('01_widescreen')
            samples['default'] = aspect()
            if h:
                key(h, VK_F1); key(h, 0x57); time.sleep(1.5); shot('02_toggled_4x3')  # W
                samples['after_off'] = aspect()
                key(h, 0x57); time.sleep(1.5); shot('03_toggled_back')
                samples['after_on'] = aspect()
                key(h, VK_F1); time.sleep(1.0); shot('04_menu_closed')
            wait(55)
        finally:
            alive = p.poll() is None
            if alive:
                p.terminate()
            code = p.wait(timeout=10)
    text = log_path.read_text(errors='replace')
    close = lambda v, want: v is not None and abs(v - want) < 1e-6
    gates = {
        'stayed_alive': alive,
        'widescreen_by_default': close(samples.get('default'), 0.75),
        'off_restores_4x3': close(samples.get('after_off'), 1.0),
        'on_again': close(samples.get('after_on'), 0.75),
        'toggles_logged': '[WIDESCREEN] F1 menu: widescreen off' in text and '[WIDESCREEN] F1 menu: widescreen on' in text,
        'captures': len([s for s in shots if s['ok']]) == 4,
        'no_fault_lines': not re.search(r'\[(CRASH|UNRESOLVED|UNIMPL|STOP)', text),
        'fixture_unchanged': inventory(FIXTURE) == expected,
    }
    shutil.rmtree(saves)
    report = dict(exit_code=code, samples=samples, shots=shots, gates=gates, passed=all(gates.values()))
    (ev / 'report.json').write_text(json.dumps(report, indent=2))
    print(json.dumps(report, indent=2))
    return 0 if report['passed'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
