"""Keep CPU wall, thread accounting and cycles separate for the owned-input gate."""
import argparse
import hashlib
import json
from pathlib import Path
import statistics

parser = argparse.ArgumentParser()
parser.add_argument('evidence', type=Path)
args = parser.parse_args()
folder = args.evidence
text = (folder/'final_run.log').read_text()
if 'qualification=pass' not in text or 'controls=pass' not in text:
    raise ValueError('Missing correctness qualification')
rows = [json.loads(line) for line in text.splitlines() if line.startswith('{')]
if len(rows) != 16:
    raise ValueError('Incomplete benchmark')
summary = []
for warm in (0, 1):
    modes = {}
    for mode in (0, 1):
        subset = [r for r in rows if r['warm_repeat'] == warm and r['candidate'] == mode]
        if {r['pair'] for r in subset} != set(range(4)) or any(r['passes'] != 128 for r in subset):
            raise ValueError('Missing alternating pair')
        modes['candidate' if mode else 'reference'] = {
            field: statistics.median(r[field]/r['passes'] for r in subset)
            for field in ('ms','thread_cpu_ms','thread_cycles','observations','decoded_bytes','new_raw_bytes')}
    summary.append(dict(warm_repeat=warm, modes=modes))
report = dict(scope='CPU-only split-source gathering, exact comparison, owned versions and remapped index sink; no GPU or game FPS',
              decision='No consistent CPU benefit. Any GPU submission benefit must be measured with these ownership costs included.',
              summaries=summary, rows=rows,
              limits=['Warm sequence is an artificial unchanged replay, not evidence of future game input stability.',
                      'Thread CPU accounting is coarsely quantized and can exceed a short wall interval; cycles are not converted to time.',
                      'No native method dispatch/deduplication, graphics state, GPU upload, draw or completion cost is timed.',
                      'Guest source bytes are reconstructed from decoded observations and verified by the actual decoder; not a raw-memory capture.'])
(folder/'report.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
print(json.dumps(summary, indent=2))
