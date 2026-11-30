"""Runtime check of the env-kill colour switch plus the tables.vpp overlay.

Usage: python tools/uncensor_candidate/runtime_check_overlay.py <evidence_dir> [--seconds N]

Modes, each on a cloned checkpoint fixture with a scale-1 window:
  uncensored  colour + overlay (the launcher default)
  retail      neither (no PUNISHER_ENV_KILL_COLOR, no overlay)
  missing     overlay directory without tables.vpp -> must exit 92 at startup
  wrong_size  overlay with a truncated tables.vpp -> must exit 92 at first open
Never touches the user's play saves; the overlay copies live in the evidence dir.
"""
from pathlib import Path
import argparse, json, re, shutil, subprocess, sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from runtime_check import ROOT, FIXTURE, inventory, run  # noqa: E402


def lines_with(r, word):
    return [l for l in r['uncensor_lines'] if word in l]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('evidence', type=Path)
    ap.add_argument('--seconds', type=float, default=60)
    a = ap.parse_args()
    ev = a.evidence.resolve()
    assert ev.is_relative_to(ROOT / 'private/test_evidence')
    check = subprocess.run([sys.executable, str(ev / 'play_candidate.py'), '--check'],
                           cwd=ROOT, capture_output=True, text=True, check=True)
    settings = json.loads(check.stdout)['settings']
    overlay = settings['PUNISHER_ASSET_OVERLAY']
    import os
    base = {k: v for k, v in os.environ.items() if not k.startswith(('RECOMP_', 'PUNISHER_'))}
    base.update({k: v for k, v in settings.items() if k != 'PUNISHER_ASSET_OVERLAY'})
    expected = json.loads(FIXTURE.with_suffix('.json').read_text())
    assert inventory(FIXTURE) == expected
    bad = ev / 'runtime_overlay_inputs'
    (bad / 'missing').mkdir(parents=True)
    (bad / 'wrong_size').mkdir()
    data = (Path(overlay) / 'tables.vpp').read_bytes()
    (bad / 'wrong_size' / 'tables.vpp').write_bytes(data[:-2048])
    (ev / 'runtime').mkdir(exist_ok=True)
    u = run(ev, 'overlay_uncensored', '1', a.seconds, base, {'PUNISHER_ASSET_OVERLAY': overlay})
    r = run(ev, 'overlay_retail', None, a.seconds, base)
    m = run(ev, 'overlay_missing', '1', 15, base, {'PUNISHER_ASSET_OVERLAY': str(bad / 'missing')})
    w = run(ev, 'overlay_wrong_size', '1', 40, base, {'PUNISHER_ASSET_OVERLAY': str(bad / 'wrong_size')})
    def text(mode):
        return (ev / 'runtime' / mode / 'game.log').read_text(errors='replace')
    tables_opens = {k: text(k).count('[PATH] ' + chr(92).join(['', 'Device', 'CdRom0', 'data', 'tables.vpp']))
                    for k in ('overlay_uncensored', 'overlay_retail')}
    gates = {
        'uncensored_colour_applied': bool(lines_with(u, 'env-kill colour: applied')),
        'uncensored_byte_zero': bool(u['samples']) and all(s['byte'] == 0 for s in u['samples']),
        'uncensored_overlay_installed': bool(lines_with(u, 'asset overlay: installed')),
        'uncensored_tables_redirected': bool(lines_with(u, 'tables.vpp ->')),
        'uncensored_tables_opened': tables_opens['overlay_uncensored'] > 0,
        'retail_no_overlay': bool(lines_with(r, 'asset overlay: retail assets')) and not lines_with(r, '->'),
        'retail_byte_one': bool(r['samples']) and all(s['byte'] == 1 for s in r['samples']),
        'missing_exit_92': m['exit_code'] == 92 and bool(lines_with(m, 'refused')),
        'wrong_size_exit_92': w['exit_code'] == 92 and bool(lines_with(w, 'refused')),
        'no_fault_lines': not u['fault_lines'] and not r['fault_lines'],
        'fixture_unchanged': inventory(FIXTURE) == expected,
    }
    shutil.rmtree(bad)
    report = dict(results=[u, r, m, w], tables_opens=tables_opens, gates=gates, passed=all(gates.values()))
    (ev / 'runtime' / 'overlay_report.json').write_text(json.dumps(report, indent=2))
    print(json.dumps(gates, indent=2), tables_opens)
    print('PASS' if report['passed'] else 'FAIL')
    return 0 if report['passed'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
