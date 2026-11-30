"""Time executor compact/full input transport offline in one pinned executable."""
import argparse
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
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--name', required=True)
    args = parser.parse_args()
    if not re.fullmatch(r'[A-Za-z0-9_-]+', args.name):
        parser.error('safe evidence name required')
    out = ROOT/'private/test_evidence'/args.name
    out.mkdir(exist_ok=False)
    exe = ROOT/'build/native/RelWithDebInfo/test_compact_inputs.exe'
    report = dict(scope='actual executor and owning CPU copy; no driver, GPU or game',
                  executable_sha256=digest(exe), game_fps=False,
                  source_head=subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT, text=True).strip())
    sources = ['tests/test_compact_inputs.c', 'CMakeLists.txt',
               'external/xboxrecomp/src/kernel/nv2a_backend.h',
               'external/xboxrecomp/src/kernel/nv2a_pb_exec.c',
               'external/xboxrecomp/src/kernel/nv2a_vsh_interp.c']
    report['source_hashes'] = {p: digest(ROOT/p) for p in sources}
    environment = {k: v for k, v in os.environ.items() if not k.startswith(('PUNISHER_', 'RECOMP_', 'XBE_'))}
    try:
        with (out/'run.log').open('w') as log:
            run = subprocess.run([str(exe), '--bench'], cwd=ROOT, env=environment,
                                 stdout=log, stderr=subprocess.STDOUT, timeout=180,
                                 creationflags=subprocess.CREATE_NO_WINDOW)
        report['exit_code'] = run.returncode
        if run.returncode:
            raise ValueError('CPU transport probe failed')
        rows = [json.loads(line.removeprefix('[COMPACT] ')) for line in
                (out/'run.log').read_text().splitlines() if line.startswith('[COMPACT] ')]
        report['rows'] = rows
        if len(rows) != 54 or digest(exe) != report['executable_sha256']:
            raise ValueError('incomplete results or changed executable')
        report['workloads'] = []
        for mask, vertices, indices in ((m, v, n) for m in (0x209, 0xA5A5, 0xFFFF) for v, n in ((4, 9), (16, 48), (512, 1536))):
            selected = [row for row in rows if row['mask'] == mask and row['vertices'] == vertices]
            if len({(r['pair'], r['compact']) for r in selected}) != 6:
                raise ValueError('missing paired measurement')
            if len({(r['input_digest'], r['index_digest']) for r in selected}) != 1:
                raise ValueError('transported output differs')
            iterations = 200000 if vertices <= 16 else 10000
            if any((r['batches'], r['vertices'], r['indices']) != (iterations, vertices, indices)
                   or r['ms'] <= 0 for r in selected):
                raise ValueError('workload mismatch')
            medians = [statistics.median(r['ms'] for r in selected if r['compact'] == mode) for mode in (0, 1)]
            report['workloads'].append(dict(mask=mask, vertices=vertices, reference_ms=medians[0], compact_ms=medians[1],
                                            speedup=medians[0]/medians[1]))
        report['accepted'] = True
    except Exception as error:
        report.update(accepted=False, error=str(error))
    (out/'report.json').write_text(json.dumps(report, indent=2)+'\n')
    print(json.dumps({k: report[k] for k in ('accepted', 'workloads', 'error') if k in report}, indent=2))
    return int(not report['accepted'])


if __name__ == '__main__':
    raise SystemExit(main())
