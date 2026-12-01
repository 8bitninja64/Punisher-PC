"""Automated check of the F1 menu's frame-rate option, driven by a controller.

Usage: python tools/uncensor_candidate/fps_menu_check.py <private/test_evidence/NEW_DIR> [--exe PATH]

Same setup as pad_menu_check.py (launcher defaults, cloned checkpoint fixture,
window scale 1, controller input through PUNISHER_MENU_PAD_LIVE). At t=30 s:
  Back+Start, RB, RB, A   open the menu, Graphics, into its options (60 fps)
  Down, A                 120 fps          (held about 6 s, then capture)
  Down, A                 Uncapped         (held about 6 s, then capture)
  Up, Up, A               60 fps again
  Back+Start              close the menu
Gates: the limiter logs 120, off and 60 in that order after the start's 60;
the settings file ends with fps_cap=60 (render_scale kept) and held
fps_cap=120 / 0 in between; captures taken, no fault lines, fixture unchanged.
"""
from pathlib import Path
import argparse, json, os, re, shutil, subprocess, sys, time

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(Path(__file__).resolve().parent)]
from runtime_check import FIXTURE, inventory  # noqa: E402
import fresh_boot_check as fb  # noqa: E402

UP, DOWN, BACK_START, A, RB = 0x0001, 0x0002, 0x0030, 0x1000, 0x0200


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('evidence', type=Path)
    ap.add_argument('--exe', type=Path, default=ROOT / 'build/native/RelWithDebInfo/punisher_probe.exe')
    a = ap.parse_args()
    ev = a.evidence.resolve()
    assert ev.is_relative_to(ROOT / 'private/test_evidence')
    ev.mkdir(parents=True, exist_ok=True)
    settings = json.loads(subprocess.run([sys.executable, 'scripts/play_native.py', '--check', '--fps-cap', '60'],
                                         cwd=ROOT, capture_output=True, text=True, check=True).stdout)['settings']
    env = {k: v for k, v in os.environ.items() if not k.startswith(('RECOMP_', 'PUNISHER_'))}
    env.update(settings)
    saves = ev / 'saves'
    if saves.exists():
        shutil.rmtree(saves)
    expected = json.loads(FIXTURE.with_suffix('.json').read_text())
    shutil.copytree(FIXTURE, saves)
    pad = ev / 'menu_pad.txt'
    pad.write_text('')
    ini = ev / 'settings.ini'
    ini.write_text('render_scale=1\n')
    env.update(PUNISHER_SAVE_DIR=str(saves), RECOMP_FB_WINDOW_SCALE='1', RECOMP_WINDOW_SCALE='1',
               PUNISHER_CRASH_DUMP=str(ev / 'crash.dmp'), PUNISHER_MENU_PAD_LIVE=str(pad),
               PUNISHER_SETTINGS=str(ini))
    log_path = ev / 'game.log'
    shots, saved = [], {}

    def press(*steps):
        with pad.open('a') as f:
            for mask, ms in steps:
                f.write(f'{mask:x} {ms}\n')
        time.sleep(sum(ms for _, ms in steps) / 1000 + 0.25 * len(steps) + 0.8)

    with log_path.open('w') as log:
        p = subprocess.Popen([str(a.exe)], cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT)
        t0 = time.monotonic()

        def wait(t):
            while time.monotonic() - t0 < t and p.poll() is None:
                time.sleep(0.25)

        def shot(name):
            h = fb.find_window(p.pid)
            if h:
                f = ev / f'{name}.bmp'
                shots.append(dict(name=name, ok=fb.capture(h, f)))

        try:
            wait(30)
            press((BACK_START, 300), (RB, 200), (RB, 200), (A, 200)); shot('01_graphics')
            press((DOWN, 150), (A, 200)); saved['120'] = ini.read_text()
            time.sleep(11); shot('02_120')
            press((DOWN, 150), (A, 200)); saved['uncapped'] = ini.read_text()
            time.sleep(11); shot('03_uncapped')
            press((UP, 150), (UP, 150), (A, 200)); saved['60'] = ini.read_text()
            time.sleep(11)
            press((BACK_START, 300)); time.sleep(1.0); shot('04_closed')
        finally:
            alive = p.poll() is None
            if alive:
                p.terminate()
            code = p.wait(timeout=10)
    text = log_path.read_text(errors='replace')
    caps = re.findall(r'\[FRAME CAP\] (\d+ fps|off)', text)
    # Frames per 5-second report, by the limit in force when it was printed.
    rates, mode = {}, None
    for line in text.splitlines():
        m = re.search(r'\[FRAME CAP\] (\d+ fps|off)$', line.strip())
        if m:
            mode, last = m.group(1), None
            continue
        m = re.search(r'\[FRAME CAP\] frames=(\d+)', line)
        if m and mode:
            n = int(m.group(1))
            if last is not None:
                rates.setdefault(mode, []).append(n - last)
            last = n
    gates = {
        'stayed_alive': alive,
        'limits_in_order': caps[-4:] == ['60 fps', '120 fps', 'off', '60 fps'],
        'menu_logged': all(s in text for s in ('[F1 MENU] frame rate 120 fps', '[F1 MENU] frame rate uncapped',
                                                '[F1 MENU] frame rate 60 fps')),
        'saved_each': 'fps_cap=120' in saved.get('120', '') and 'fps_cap=0' in saved.get('uncapped', '')
                      and 'fps_cap=60' in saved.get('60', ''),
        'render_scale_kept': 'render_scale=1' in ini.read_text() and 'fps_cap=60' in ini.read_text(),
        'captures': len([s for s in shots if s['ok']]) == 4,
        'no_fault_lines': not re.search(r'\[(CRASH|UNRESOLVED|UNIMPL|STOP)', text),
        'fixture_unchanged': inventory(FIXTURE) == expected,
    }
    shutil.rmtree(saves)
    report = dict(exit_code=code, limits=caps, frames_per_report=rates, saved=saved, shots=shots, gates=gates,
                  passed=all(gates.values()))
    (ev / 'report.json').write_text(json.dumps(report, indent=2))
    print(json.dumps(report, indent=2))
    return 0 if report['passed'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
