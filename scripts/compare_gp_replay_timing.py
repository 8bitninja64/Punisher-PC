"""Bounded alternating DLL comparison using exact recorded GP bus/output checks."""
import argparse
import csv
import hashlib
import json
import os
from pathlib import Path
import re
import statistics
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--reference', type=Path, required=True)
    ap.add_argument('--candidate', type=Path, required=True)
    ap.add_argument('--trace', type=Path, action='append', required=True)
    ap.add_argument('--name', required=True)
    args = ap.parse_args()
    if not re.fullmatch('[A-Za-z0-9_]+', args.name) or not 1 <= len(args.trace) <= 2:
        raise ValueError('Use a new evidence name and one or two existing traces')
    dlls = {k: getattr(args, k).resolve(strict=True) for k in ('reference', 'candidate')}
    traces = [p.resolve(strict=True) for p in args.trace]
    exe = ROOT/'build/native/RelWithDebInfo/replay_gp_trace_dll.exe'
    out = ROOT/'private/test_evidence'/args.name
    out.mkdir(exist_ok=False)
    report = dict(scope='Offline replay CPU call wall including validated recorded bus IO; not live audio deadlines or FPS.',
                  gate='Exact replay in every run; candidate maximum frame <=90% and total frame wall <=102% of paired reference in both orders on each trace.',
                  inputs={str(p): digest(p) for p in [exe, *dlls.values(), *traces]}, runs=[])
    report_path = out/'report.json'

    def save():
        report_path.write_text(json.dumps(report, indent=2)+'\n')

    save()
    env = {k: v for k, v in os.environ.items() if not k.startswith(('RECOMP_', 'PUNISHER_'))}
    for ti, trace in enumerate(traces):
        for order, labels in enumerate((('reference', 'candidate'), ('candidate', 'reference'))):
            for label in labels:
                stem = f'trace{ti}_{order}_{label}'
                timing = out/(stem+'.csv')
                command = [str(exe), str(trace), '--timings', str(timing)]
                env['PUNISHER_GP_DLL'] = str(dlls[label])
                try:
                    done = subprocess.run(command, env=env, capture_output=True, timeout=30)
                    code, stdout, stderr = done.returncode, done.stdout, done.stderr
                except subprocess.TimeoutExpired as error:
                    code, stdout, stderr = 'timeout', error.stdout or b'', error.stderr or b''
                (out/(stem+'.stdout')).write_bytes(stdout)
                (out/(stem+'.stderr')).write_bytes(stderr)
                row = dict(trace=ti, order=order, backend=label, exit=code, command=command)
                report['runs'].append(row)
                save()
                if code != 0:
                    return 1
                result = json.loads(stdout)
                rows = list(csv.DictReader(timing.open()))
                times = [float(r['elapsed_us']) for r in rows if r['operation'] == 'frame']
                if not times or len(times) != result['frames']:
                    raise ValueError('Incomplete frame timing')
                row.update(execution=result, median_us=statistics.median(times), max_us=max(times),
                           total_us=sum(times), over_667us=sum(t > 667 for t in times))
                save()
                print(stem, row['median_us'], row['max_us'], flush=True)
    pairs = []
    for ti in range(len(traces)):
        for order in range(2):
            pair = {r['backend']: r for r in report['runs'] if r['trace'] == ti and r['order'] == order}
            ref, cand = pair['reference'], pair['candidate']
            # Cycles may legitimately differ across backend instruction batching;
            # the replay itself requires exact reads/writes/return/output bytes.
            pairs.append(dict(trace=ti, order=order,
                              max_ratio=cand['max_us']/ref['max_us'],
                              total_ratio=cand['total_us']/ref['total_us'],
                              passed=cand['max_us'] <= .9*ref['max_us'] and cand['total_us'] <= 1.02*ref['total_us']))
    report['pairs'] = pairs
    report['inputs_unchanged'] = all(digest(Path(p)) == h for p, h in report['inputs'].items())
    report['gate_passed'] = report['inputs_unchanged'] and all(p['passed'] for p in pairs)
    save()
    print(json.dumps(dict(pairs=pairs, gate_passed=report['gate_passed']), indent=2))
    return 0 if report['inputs_unchanged'] else 1


if __name__ == '__main__':
    raise SystemExit(main())
