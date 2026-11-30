"""Boot a candidate from an EMPTY save directory, as a new player would.

Usage: python tools/uncensor_candidate/fresh_boot_check.py <evidence_dir> [--seconds N]

Uses the candidate launcher's exact settings (window scale 1) but no checkpoint
fixture: the save directory starts empty, so the title must build its own
cache partition copies and create its own profile data. Records which files the
game created, fault lines, and periodic window captures (PrintWindow) under
<evidence_dir>/fresh_boot/.
"""
from pathlib import Path
import argparse, ctypes, ctypes.wintypes as wt, json, os, re, subprocess, sys, time

ROOT = Path(__file__).resolve().parents[2]
u32 = ctypes.WinDLL('user32', use_last_error=True)
g32 = ctypes.WinDLL('gdi32')


def find_window(pid):
    found = []
    proc = ctypes.WINFUNCTYPE(wt.BOOL, wt.HWND, wt.LPARAM)

    def cb(hwnd, _):
        p = wt.DWORD()
        u32.GetWindowThreadProcessId(hwnd, ctypes.byref(p))
        if p.value == pid and u32.IsWindowVisible(hwnd):
            found.append(hwnd)
        return True
    u32.EnumWindows(proc(cb), 0)
    return found[0] if found else None


def capture(hwnd, path):
    r = wt.RECT()
    u32.GetClientRect(hwnd, ctypes.byref(r))
    w, h = r.right, r.bottom
    if w <= 0 or h <= 0:
        return False
    hdc = u32.GetDC(hwnd)
    mem = g32.CreateCompatibleDC(hdc)
    bmp = g32.CreateCompatibleBitmap(hdc, w, h)
    g32.SelectObject(mem, bmp)
    ok = u32.PrintWindow(hwnd, mem, 3)
    class BIH(ctypes.Structure):
        _fields_ = [('biSize', wt.DWORD), ('biWidth', ctypes.c_long), ('biHeight', ctypes.c_long),
                    ('biPlanes', wt.WORD), ('biBitCount', wt.WORD), ('biCompression', wt.DWORD),
                    ('biSizeImage', wt.DWORD), ('biXPelsPerMeter', ctypes.c_long),
                    ('biYPelsPerMeter', ctypes.c_long), ('biClrUsed', wt.DWORD), ('biClrImportant', wt.DWORD)]
    bih = BIH(ctypes.sizeof(BIH), w, -h, 1, 24, 0, 0, 0, 0, 0, 0)
    stride = (w * 3 + 3) & ~3
    buf = ctypes.create_string_buffer(stride * h)
    g32.GetDIBits(mem, bmp, 0, h, buf, ctypes.byref(bih), 0)
    g32.DeleteObject(bmp); g32.DeleteDC(mem); u32.ReleaseDC(hwnd, hdc)
    import struct
    header = struct.pack('<2sIHHI', b'BM', 54 + len(buf.raw), 0, 0, 54)
    info = struct.pack('<IiiHHIIiiII', 40, w, -h, 1, 24, 0, len(buf.raw), 0, 0, 0, 0)
    path.write_bytes(header + info + buf.raw)
    return bool(ok)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('evidence', type=Path)
    ap.add_argument('--seconds', type=float, default=150)
    ap.add_argument('--retail', action='store_true', help='no colour/overlay settings')
    a = ap.parse_args()
    ev = a.evidence.resolve()
    assert ev.is_relative_to(ROOT / 'private/test_evidence')
    check = subprocess.run([sys.executable, str(ev / 'play_candidate.py'), '--check'],
                           cwd=ROOT, capture_output=True, text=True, check=True)
    settings = json.loads(check.stdout)['settings']
    out = ev / ('fresh_boot_retail' if a.retail else 'fresh_boot')
    out.mkdir(exist_ok=False)
    saves = out / 'saves'
    saves.mkdir()
    env = {k: v for k, v in os.environ.items() if not k.startswith(('RECOMP_', 'PUNISHER_'))}
    env.update(settings)
    if a.retail:
        env.pop('PUNISHER_ENV_KILL_COLOR', None)
        env.pop('PUNISHER_ASSET_OVERLAY', None)
    env.update(PUNISHER_SAVE_DIR=str(saves), RECOMP_FB_WINDOW_SCALE='1', PUNISHER_CRASH_DUMP=str(out / 'crash.dmp'))
    log = out / 'game.log'
    shots = []
    with log.open('w') as f:
        p = subprocess.Popen([str(ev / 'native' / 'punisher_probe.exe')], cwd=ROOT, env=env, stdout=f, stderr=subprocess.STDOUT)
        start = time.monotonic()
        nxt = 20
        try:
            while time.monotonic() - start < a.seconds and p.poll() is None:
                t = time.monotonic() - start
                if t >= nxt:
                    hwnd = find_window(p.pid)
                    if hwnd:
                        shot = out / f'shot_{int(t):03d}s.bmp'
                        shots.append(dict(t=round(t, 1), file=shot.name, ok=capture(hwnd, shot)))
                    nxt += 30
                time.sleep(0.5)
        finally:
            exited = p.poll() is not None
            if p.poll() is None:
                p.terminate()
            code = p.wait(timeout=10)
    text = log.read_text(errors='replace')
    created = sorted(str(q.relative_to(saves)).replace('\\', '/') + (f' ({q.stat().st_size})' if q.is_file() else '/')
                     for q in saves.rglob('*'))
    report = dict(exited_by_itself=exited, exit_code=code, seconds=a.seconds, shots=shots,
                  uncensor_lines=[l for l in text.splitlines() if '[UNCENSOR]' in l],
                  fault_lines=[l for l in text.splitlines() if re.search(r'\[(CRASH|UNRESOLVED|UNIMPL)', l)][:20],
                  created=created, log_lines=len(text.splitlines()))
    (out / 'report.json').write_text(json.dumps(report, indent=2))
    print(json.dumps({k: v for k, v in report.items() if k != 'created'}, indent=2))
    print('created', len(created), 'entries'); print('\n'.join(created[:40]))


if __name__ == '__main__':
    main()
