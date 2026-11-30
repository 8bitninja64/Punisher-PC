"""Automated check of the in-game F1 menu on the normal build.

Usage: python tools/uncensor_candidate/f1_menu_check.py <private/test_evidence/NEW_DIR> [--exe PATH]

Runs the executable with scripts/play_native.py's default settings on a cloned
checkpoint fixture (window scale 1), then:
  t=10 s  capture (startup hint "F1: menu" expected)
  t=30 s  capture the game, press F1, capture the open menu
          press U (the menu's Uncensored hotkey) and
          capture; the log must say "uncensored off" and the guest byte
          0x38E3C8 must read 1 (retail black-and-white) afterwards
  F1 again closes the menu; capture.
Window messages are posted to the game window only (PostMessage), so nothing
else on the desktop receives keys.
"""
from pathlib import Path
import argparse, ctypes, ctypes.wintypes as wt, json, os, re, shutil, subprocess, sys, time

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(Path(__file__).resolve().parent)]
from runtime_check import FIXTURE, inventory, read_byte, VA  # noqa: E402
import fresh_boot_check as fb  # noqa: E402

u32 = ctypes.WinDLL('user32')
WM_KEYDOWN, WM_KEYUP = 0x0100, 0x0101
VK_F1, VK_DOWN, VK_SPACE = 0x70, 0x28, 0x20


def key(hwnd, vk):
    u32.PostMessageW(hwnd, WM_KEYDOWN, vk, 1)
    time.sleep(0.15)
    u32.PostMessageW(hwnd, WM_KEYUP, vk, 0xC0000001)
    time.sleep(0.6)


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
        try:
            wait(10); shot('01_startup_hint')
            wait(30); h = shot('02_game')
            samples['before'] = read_byte(p.pid, offset + VA) if offset else None
            if h:
                key(h, VK_F1); shot('03_menu_open')
                key(h, 0x55); time.sleep(1.0); shot('04_toggled_off')  # U = Uncensored hotkey
                samples['after_toggle'] = read_byte(p.pid, offset + VA) if offset else None
                key(h, VK_F1); time.sleep(1.0); shot('05_menu_closed')
            wait(42)
        finally:
            alive = p.poll() is None
            if alive:
                p.terminate()
            code = p.wait(timeout=10)
    text = log_path.read_text(errors='replace')
    gates = {
        'stayed_alive': alive,
        'uncensored_at_boot': samples.get('before') == 0,
        'menu_toggle_logged': '[UNCENSOR] F1 menu: uncensored off' in text,
        'byte_retail_after_toggle': samples.get('after_toggle') == 1,
        'captures': len([s for s in shots if s['ok']]) == 5,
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
