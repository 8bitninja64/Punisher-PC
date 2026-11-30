"""Summarize retained diagnostic samples; never label them quiet FPS results."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re

CPU = re.compile(r'\[THREAD CPU\] thread=(\d+) kernel_ms=([\d.]+) user_ms=([\d.]+)')
SAMPLE = re.compile(r'\[SAMPLE\] thread=(\d+) native RIP=[0-9A-F]+(?: ([^\r\n]+))?')


def summarize(folder):
    report = json.loads((folder/'report.json').read_text())
    if not report['profile'] or not report['measurement_complete']:
        raise ValueError('Requires a completed diagnostic profile')
    log = (folder/'run.log').read_text(errors='replace')
    snapshots = []
    for chunk in log.split('[PADWAIT]')[:-1]:
        values = {int(t): float(k)+float(u) for t,k,u in CPU.findall(chunk)}
        if len(values) > 1:
            snapshots.append(values)
    previous, last = snapshots[-2:]
    deltas = sorted((dict(thread=t,cpu_ms=v-previous[t]) for t,v in last.items() if t in previous),
                    key=lambda row:-row['cpu_ms'])
    timed = log.split('[BENCH] measurement started',1)[1]
    counts = Counter((int(t), (label or '(unsymbolized)').split(' D:')[0]) for t,label in SAMPLE.findall(timed))
    result = dict(executable_sha256=report['executable_sha256'],
                  log_sha256=hashlib.sha256((folder/'run.log').read_bytes()).hexdigest(),
                  timing_is_diagnostic=True, scene_requires_separate_review=True,
                  snapshot_note='CPU deltas between last two complete sampling groups, roughly ten seconds; not exactly the benchmark interval.',
                  last_snapshot_cpu_deltas=deltas,
                  timed_samples=[dict(thread=t,symbol=s,count=c) for (t,s),c in counts.most_common()],
                  renderer_reports=[l for l in timed.splitlines() if l.startswith(('[D3D11 TIME]','[D3D11 FLUSH]','[D3D11 DETAIL]'))],
                  audio_reports=[l for l in timed.splitlines() if l.startswith('[AUDIO-HOST]')])
    (folder/'profile_summary.json').write_text(json.dumps(result,indent=2)+'\n')
    return result


if __name__ == '__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder',type=Path)
    result=summarize(parser.parse_args().folder)
    print(json.dumps(result['last_snapshot_cpu_deltas'][:8],indent=2))
