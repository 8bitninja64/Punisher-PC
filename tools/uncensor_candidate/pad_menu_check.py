"""Automated check of the F1 menu driven by a controller, on the normal build.

Usage: python tools/uncensor_candidate/pad_menu_check.py <private/test_evidence/NEW_DIR> [--exe PATH]

Same setup as f1_menu_check.py (launcher defaults, cloned checkpoint fixture,
window scale 1). Controller input comes from the menu's test hook
PUNISHER_MENU_PAD_LIVE (lines "<hex XInput buttons> <ms>"), which the menu
merges with the physical pads. At t=30 s:
  Back+Start  opens the menu                          capture
  A           selects the Game section (focus moves to its options)
  A           toggles Uncensored off                  capture
  B, RB, RB   back to the list, then Display, Graphics capture
  Back+Start  closes the menu                         capture
Gates: open/close logged, the toggle logged and the guest byte 0x38E3C8 reads 1
(retail) afterwards, captures taken, no fault lines, fixture unchanged.
"""
from pathlib import Path
import argparse, json, os, re, shutil, subprocess, sys, time

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(Path(__file__).resolve().parent)]
from runtime_check import FIXTURE, inventory, read_byte, VA  # noqa: E402
import fresh_boot_check as fb  # noqa: E402

BACK_START, A, B, RB = 0x0030, 0x1000, 0x2000, 0x0200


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
    pad = ev / 'menu_pad.txt'
    pad.write_text('')
    env.update(PUNISHER_SAVE_DIR=str(saves), RECOMP_FB_WINDOW_SCALE='1', RECOMP_WINDOW_SCALE='1',
               PUNISHER_CRASH_DUMP=str(ev / 'crash.dmp'), PUNISHER_MENU_PAD_LIVE=str(pad),
               PUNISHER_SETTINGS=str(ev / 'settings.ini'))
    log_path = ev / 'game.log'
    shots, samples = [], {}

    def press(*steps):
        with pad.open('a') as f:
            for mask, ms in steps:
                f.write(f'{mask:x} {ms}\n')
        time.sleep(sum(ms for _, ms in steps) / 1000 + 0.25 * len(steps) + 0.8)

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
            wait(30); shot('01_game')
            samples['before'] = read_byte(p.pid, offset + VA) if offset else None
            press((BACK_START, 300)); shot('02_menu_open')
            press((A, 200), (A, 200)); shot('03_uncensored_off')
            samples['after_toggle'] = read_byte(p.pid, offset + VA) if offset else None
            press((B, 200), (RB, 200), (RB, 200)); shot('04_graphics')
            press((BACK_START, 300)); time.sleep(1.0); shot('05_menu_closed')
            wait(60)
        finally:
            alive = p.poll() is None
            if alive:
                p.terminate()
            code = p.wait(timeout=10)
    text = log_path.read_text(errors='replace')
    gates = {
        'stayed_alive': alive,
        'opened_by_pad': '[F1 MENU] opened' in text,
        'toggle_by_pad_logged': '[UNCENSOR] F1 menu: uncensored off' in text,
        'byte_retail_after_toggle': samples.get('before') == 0 and samples.get('after_toggle') == 1,
        'closed_by_pad': '[F1 MENU] closed' in text,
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
