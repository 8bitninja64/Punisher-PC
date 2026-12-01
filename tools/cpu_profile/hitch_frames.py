"""What both threads were doing during slow frames.

    python tools/cpu_profile/hitch_frames.py RUN_DIR DECODE.json GAME.json [--over 17.7] [--before 1]

RUN_DIR holds frames.csv and run.log (levels harness); the run log's
"[BENCH] measurement started qpc=... freq=..." line anchors frame k's flip at
start + sum(frame_ms[:k+1]). For every frame over --over ms, takes the
samples of each thread from the end of the frame --before frames earlier to
the slow frame's flip, and prints, per slow frame, the most common stack
signature (our own innermost functions) of each thread, then a summary over
all slow frames against the whole run.
"""
import argparse
import csv
import json
import re
import sys
from collections import Counter
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from summarize_modules import symbolize  # noqa: E402


def load(path):
    cap = json.loads(Path(path).read_text(encoding='utf-8'))
    mods = sorted(((m['base'], m['size'], m['path']) for m in cap['modules']), key=lambda m: m[0])

    def locate(pc):
        for base, size, p in mods:
            if base <= pc < base + size:
                return p, pc - base
        return None, pc
    wanted = {}
    for s in cap['samples']:
        for pc in s['pc']:
            p, off = locate(pc)
            if p:
                wanted.setdefault(p, set()).add(off)
    names = {p: symbolize(p, sorted(o)) for p, o in wanted.items()}

    def name(pc):
        p, off = locate(pc)
        return f'{Path(p).name.split(".")[0]}!{names[p].get(off, "?")}' if p else '?'
    out = []
    for s in cap['samples']:
        frames = [name(pc) for pc in s['pc']]
        out.append((s['ticks'], frames))
    return out


def sig(frames, depth=3):
    own = [f.split('!', 1)[1] for f in frames if f.startswith('punisher_')]
    leaf = frames[0].split('!')[0] if frames and not frames[0].startswith('punisher_') else ''
    return (leaf + ':' if leaf else '') + ' < '.join(own[:depth])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('run', type=Path)
    ap.add_argument('decode')
    ap.add_argument('game')
    ap.add_argument('--over', type=float, default=17.7)
    ap.add_argument('--before', type=int, default=1)
    ap.add_argument('--depth', type=int, default=3)
    a = ap.parse_args()
    m = re.search(r'measurement started qpc=(\d+) freq=(\d+)', (a.run / 'run.log').read_text(errors='replace'))
    q0, freq = int(m.group(1)), int(m.group(2))
    ms = [float(r['frame_ms']) for r in csv.DictReader(open(a.run / 'frames.csv'))]
    ends, t = [], q0
    for x in ms:
        t += x * freq / 1000.0
        ends.append(t)
    threads = {'decode': load(a.decode), 'game': load(a.game)}
    slow = [i for i, x in enumerate(ms) if x > a.over]
    total = {k: Counter(sig(f, a.depth) for _, f in v) for k, v in threads.items()}
    hit = {k: Counter() for k in threads}
    for i in slow:
        lo = ends[i - a.before - 1] if i - a.before - 1 >= 0 else q0
        hi = ends[i]
        print(f'== frame {i}: {ms[i]:.1f} ms (prev {ms[i-1]:.1f})')
        for k, v in threads.items():
            c = Counter(sig(f, a.depth) for tk, f in v if lo <= tk <= hi)
            hit[k].update(c)
            n = sum(c.values()) or 1
            print(f'  {k}: ' + ' | '.join(f'{100*x/n:.0f}% {s}' for s, x in c.most_common(4)))
    for k in threads:
        n_hit, n_all = sum(hit[k].values()) or 1, sum(total[k].values()) or 1
        print(f'-- {k}: share in slow windows vs whole run')
        rows = sorted(hit[k], key=lambda s: hit[k][s] / n_hit - total[k][s] / n_all, reverse=True)
        for s in rows[:10]:
            print(f'  {100*hit[k][s]/n_hit:5.1f}% vs {100*total[k][s]/n_all:5.1f}%  {s}')


if __name__ == '__main__':
    main()
