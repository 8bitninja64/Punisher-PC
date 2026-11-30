"""Runtime check of the uncensored-by-default normal build.

Usage: python tools/uncensor_candidate/runtime_check_default.py <private/test_evidence/NEW_DIR> [--seconds N]

Copies the normal executable into NEW_DIR/native (so nothing under build/ is
touched while it runs) and runs it on cloned checkpoint fixtures with the
exact settings scripts/play_native.py chooses:
  default  play_native.py defaults (colour + overlay) -> byte 0x38E3C8 == 0,
           tables.vpp redirected to the ISO-built overlay
  retail   play_native.py --retail -> byte == 1, no redirect
  bare     no PUNISHER_* uncensor variables at all (running the exe directly)
           -> still uncensored (hook defaults), overlay picked up by default
Also checks that the overlay archive carries the restored table edits.
"""
from pathlib import Path
import argparse, json, os, shutil, subprocess, sys

ROOT = Path(__file__).resolve().parents[2]
sys.path[:0] = [str(Path(__file__).resolve().parent), str(ROOT / 'tools')]
from runtime_check import FIXTURE, inventory, run  # noqa: E402
import vpp_inspect  # noqa: E402


def launcher_settings(*extra):
    out = subprocess.run([sys.executable, 'scripts/play_native.py', '--check', *extra],
                         cwd=ROOT, capture_output=True, text=True, check=True).stdout
    return json.loads(out)['settings']


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('evidence', type=Path)
    ap.add_argument('--seconds', type=float, default=60)
    a = ap.parse_args()
    ev = a.evidence.resolve()
    assert ev.is_relative_to(ROOT / 'private/test_evidence')
    (ev / 'native').mkdir(parents=True, exist_ok=True)
    for n in ('punisher_probe.exe', 'punisher_probe.pdb', 'punisher_probe.exe.build.json'):
        shutil.copy2(ROOT / 'build/native/RelWithDebInfo' / n, ev / 'native' / n)
    for f in ('punisher_game.dll', 'punisher_game.pdb', 'SDL2.dll', 'gamecontrollerdb.txt', 'controllers.json'):
        src = ROOT / 'build/native/RelWithDebInfo' / f
        if src.exists():
            shutil.copy2(src, ev / 'native' / f)
    expected = json.loads(FIXTURE.with_suffix('.json').read_text())
    assert inventory(FIXTURE) == expected
    clean = {k: v for k, v in os.environ.items() if not k.startswith(('RECOMP_', 'PUNISHER_'))}
    d_set, r_set = launcher_settings(), launcher_settings('--retail')
    base = dict(clean); base.update({k: v for k, v in d_set.items() if k not in ('PUNISHER_ENV_KILL_COLOR', 'PUNISHER_ASSET_OVERLAY', 'PUNISHER_CRASH_DUMP', 'PUNISHER_SAVE_DIR')})
    dflt = run(ev, 'default', d_set['PUNISHER_ENV_KILL_COLOR'], a.seconds, base,
               {'PUNISHER_ASSET_OVERLAY': d_set['PUNISHER_ASSET_OVERLAY']})
    retail = run(ev, 'retail', r_set['PUNISHER_ENV_KILL_COLOR'], a.seconds, base,
                 {'PUNISHER_ASSET_OVERLAY': r_set['PUNISHER_ASSET_OVERLAY']})
    bare = run(ev, 'bare', None, a.seconds, base)
    tables = (ROOT / 'private/uncensor_assets/overlay/tables.vpp').read_bytes()
    entry = next(e for e in vpp_inspect.index(tables)['entries'] if e['name'].lower() == 'env_kills.tbl')
    text = vpp_inspect.read_entry(tables, entry).decode('latin-1')
    def has(l, w): return any(w in x for x in l['uncensor_lines'])
    gates = {
        'default_colour': has(dflt, 'colour: applied') and bool(dflt['samples']) and all(s['byte'] == 0 for s in dflt['samples']),
        'default_overlay': has(dflt, 'tables.vpp ->'),
        'retail_bw': has(retail, 'retail (black and white kept)') and bool(retail['samples']) and all(s['byte'] == 1 for s in retail['samples']),
        'retail_tables': has(retail, 'asset overlay: retail assets') and not has(retail, 'tables.vpp ->'),
        'bare_exe_uncensored': has(bare, 'colour: applied') and has(bare, 'tables.vpp ->')
                               and bool(bare['samples']) and all(s['byte'] == 0 for s in bare['samples']),
        'overlay_has_punch_face_decals': text.count('"use_decal" )') >= 4,
        'overlay_has_rail_blood': text.count('"blood_area2"') >= 6,
        'no_fault_lines': not (dflt['fault_lines'] or retail['fault_lines'] or bare['fault_lines']),
        'fixture_unchanged': inventory(FIXTURE) == expected,
    }
    report = dict(results=[dflt, retail, bare], gates=gates, passed=all(gates.values()))
    (ev / 'runtime').mkdir(exist_ok=True)
    (ev / 'runtime' / 'default_report.json').write_text(json.dumps(report, indent=2))
    print(json.dumps(gates, indent=2))
    print('PASS' if report['passed'] else 'FAIL')
    return 0 if report['passed'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
