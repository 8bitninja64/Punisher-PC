"""List the symbols that cross between generated game code and the runtime (Linux build).

Reads the object files of a configured Linux build (build/linux) with readelf:
  - imports: symbols the generated code references but does not define, with where the
    runtime defines them and whether they are thread-local (TLS), data or functions;
  - exports: symbols the runtime references that the generated code defines.
Used to design and check the game-module ABI (docs/RELEASE_MODEL_TENCHU.md, phase A).

    python3 tools/module_split/boundary.py [build/linux] [--json out.json]
"""
import json
import subprocess
import sys
from pathlib import Path

LIBC = {'atan2', 'calloc', 'cos', 'expm1', 'fmod', 'frexp', 'ldexp', 'log2', 'memcpy', 'memset', 'remquo',
        'scalbn', 'sin', 'sincos', 'sqrt', 'sqrtf', 'tan', 'truncf', '_GLOBAL_OFFSET_TABLE_', '__stack_chk_fail',
        '_setjmp', 'floor', 'ceil', 'pow', 'exp', 'log', 'log10', 'atan', 'fabs', 'exp2', 'round', 'lrint'}


def symbols(path):
    """(defined {name: kind}, undefined set) of one object or archive."""
    out = subprocess.run(['readelf', '-sW', str(path)], capture_output=True, text=True).stdout
    defined, undefined = {}, set()
    for line in out.splitlines():
        f = line.split()
        if len(f) < 8 or not f[0].endswith(':'):
            continue
        kind, bind, ndx, name = f[3], f[4], f[6], f[7]
        if bind not in ('GLOBAL', 'WEAK'):
            continue
        if ndx == 'UND':
            undefined.add(name)
        else:
            defined[name] = kind
    return defined, undefined


def main():
    build = Path(sys.argv[1] if len(sys.argv) > 1 and not sys.argv[1].startswith('--') else 'build/linux')
    objects = [p for p in build.rglob('*.o') if 'punisher_linux.dir' in str(p) or '/xboxrecomp' in str(p)]
    gen = [p for p in objects if 'generated/xboxrecomp' in str(p)]
    runtime = [p for p in objects if p not in gen and 'test' not in p.name]
    runtime += list(build.glob('*.a')) + list(build.glob('xboxrecomp/**/*.a'))
    gdef, gund = {}, set()
    for p in gen:
        d, u = symbols(p)
        gdef.update(d)
        gund |= u
    rdef, rund, where = {}, set(), {}
    for p in runtime:
        d, u = symbols(p)
        for k, v in d.items():
            rdef.setdefault(k, v)
            where.setdefault(k, p.name)
        rund |= u
    imports = sorted(s for s in gund - set(gdef) if s not in LIBC)
    exports = sorted(s for s in rund & set(gdef))
    report = {'imports': {s: {'kind': rdef.get(s, '?'), 'defined_in': where.get(s, '?')} for s in imports},
              'exports': {s: gdef[s] for s in exports}}
    if '--json' in sys.argv:
        Path(sys.argv[sys.argv.index('--json') + 1]).write_text(json.dumps(report, indent=1) + '\n')
    for s, v in report['imports'].items():
        print(f"import {v['kind']:7} {s:32} {v['defined_in']}")
    for s, k in report['exports'].items():
        print(f'export {k:7} {s}')


if __name__ == '__main__':
    main()
