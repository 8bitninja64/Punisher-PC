"""Summarize a PUNISHER_CPU_CAPTURE / PUNISHER_GAME_CPU_CAPTURE stack capture across modules.

Unlike scripts/summarize_cpu_capture.py (one executable), this resolves every frame against
the module it falls in -- the runtime, the game module (punisher_game.dll) or system DLLs --
with llvm-symbolizer and the module's PDB, so a game-module build profiles too.

    python tools/cpu_profile/summarize_modules.py CAPTURE.json [--top 30]

Prints self time (leaf function) and inclusive time (function anywhere on the stack), as a
share of samples, plus the share by module. --callers attributes samples whose leaf is in a
system DLL to the nearest caller in our own modules (punisher_*), e.g. what calls memcpy.
"""
import argparse
import json
import subprocess
from collections import Counter, defaultdict
from pathlib import Path

SYMBOLIZER = Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/bin/llvm-symbolizer.exe')


def symbolize(module_path, offsets):
    """{offset: function name} for one module (relative virtual addresses)."""
    if not offsets:
        return {}
    query = '\n'.join(f'0x{o:x}' for o in offsets) + '\n'
    r = subprocess.run([str(SYMBOLIZER), f'--obj={module_path}', '--functions=linkage', '--no-inlines',
                        '--relative-address', '--output-style=LLVM'], input=query, capture_output=True, text=True)
    names, blocks = {}, [b for b in r.stdout.split('\n\n') if b.strip()]
    for o, block in zip(offsets, blocks):
        first = block.strip().splitlines()[0]
        names[o] = first if first and first != '??' else f'?+0x{o:x}'
    return names


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('capture', type=Path)
    ap.add_argument('--top', type=int, default=30)
    ap.add_argument('--callers', action='store_true', help='attribute system-DLL leaves to our nearest caller')
    a = ap.parse_args()
    cap = json.loads(a.capture.read_text(encoding='utf-8'))
    modules = sorted(((m['base'], m['size'], m['path']) for m in cap['modules']), key=lambda m: m[0])

    def locate(pc):
        for base, size, path in modules:
            if base <= pc < base + size:
                return path, pc - base
        return None, pc

    samples = cap['samples']
    wanted = defaultdict(set)
    for s in samples:
        for pc in s['pc']:
            path, off = locate(pc)
            if path:
                wanted[path].add(off)
    names = {path: symbolize(path, sorted(offs)) for path, offs in wanted.items()}

    def name(pc):
        path, off = locate(pc)
        if not path:
            return '<unknown>'
        return f'{Path(path).name}!{names[path].get(off, "?")}'

    self_count, incl_count, mod_count, ours = Counter(), Counter(), Counter(), Counter()
    for s in samples:
        if not s['pc']:
            continue
        frames = [name(pc) for pc in s['pc']]
        self_count[frames[0]] += 1
        mod_count[frames[0].split('!')[0]] += 1
        for f in set(frames):
            incl_count[f] += 1
        if not frames[0].startswith('punisher_'):
            caller = next((f for f in frames if f.startswith('punisher_')), '<none>')
            ours[f"{frames[0].split('!')[0]} <- {caller}"] += 1
    n = sum(1 for s in samples if s['pc'])
    print(f'{a.capture.name}: {n} samples, thread {cap.get("thread_id")}')
    print('-- by module (self) --')
    for m, c in mod_count.most_common(8):
        print(f'{100 * c / n:5.1f}%  {m}')
    print('-- self --')
    for f, c in self_count.most_common(a.top):
        print(f'{100 * c / n:5.1f}%  {f}')
    if a.callers:
        print('-- system-DLL leaves by nearest own caller --')
        for f, c in ours.most_common(a.top):
            print(f'{100 * c / n:5.1f}%  {f}')
    print('-- inclusive --')
    for f, c in incl_count.most_common(a.top):
        print(f'{100 * c / n:5.1f}%  {f}')


if __name__ == '__main__':
    main()
