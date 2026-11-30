"""Validate a complete diagnostic frame; keep CPU and GPU domains separate."""
import argparse
import csv
import json
import math
from pathlib import Path


def summarize(path):
    with path.open() as f:
        header = f.readline().strip()
        if not header.startswith('# '):
            raise ValueError('Missing status header')
        meta = dict(word.split('=', 1) for word in header[2:].split())
        rows = list(csv.DictReader(f))
    if meta['status'] != 'complete' or int(meta['skipped']) or int(meta['disjoint']):
        raise ValueError('Incomplete, overflowed or disjoint timestamp capture')
    frequency = int(meta['frequency'])
    if frequency <= 0 or not rows or len(rows) != int(meta['count']):
        raise ValueError('Invalid frequency/count')
    gpu = cpu = 0.0
    previous = None
    for i, r in enumerate(rows):
        a, b = int(r['gpu_start']), int(r['gpu_end'])
        g, c = float(r['gpu_ms']), float(r['cpu_call_ms'])
        if (int(r['draw']) != i or r['ready'] != '1' or a < 0 or b < a
                or (previous is not None and a < previous)
                or not math.isfinite(g) or not math.isfinite(c) or c < 0
                or abs(g - (b-a)*1000/frequency) > 1e-8):
            raise ValueError('Invalid/unordered timestamp row')
        previous = b
        gpu += g
        cpu += c
    envelope = (int(rows[-1]['gpu_end'])-int(rows[0]['gpu_start']))*1000/frequency
    return dict(draws=len(rows), gpu_draw_intervals_ms=gpu, gpu_envelope_ms=envelope,
                between_draw_intervals_ms=max(0, envelope-gpu), cpu_draw_calls_ms=cpu,
                scope='Instrumented single-frame draw intervals only; excludes separately issued clears/copies. Envelope gaps include submission starvation and other GPU commands. Not utilization, queue latency, quiet FPS or additive CPU+GPU frame cost.')


if __name__ == '__main__':
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('capture', type=Path)
    ap.add_argument('--output', type=Path, required=True)
    args = ap.parse_args()
    result = summarize(args.capture)
    with args.output.open('x') as f:
        json.dump(result, f, indent=2)
    print(json.dumps(result, indent=2))
