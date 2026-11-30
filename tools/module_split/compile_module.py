"""Compile the game module (punisher_game.dll / .so) from the translated code with Zig.

What a player's first start runs (tools/make_module.py), and what a source checkout can run
instead of the CMake target. Zig's clang compiles every unit in parallel and links the
module; no Visual Studio or system compiler is needed. Modeled on the Tenchu Z port's
tools/compile_module.py.

    python tools/module_split/compile_module.py --gen private/generated/xboxrecomp --zig PATH/zig[.exe]
        [--out build/native/RelWithDebInfo/punisher_game.dll] [--obj DIR] [--jobs N]

Prints "[n/N] unit" as units finish and, on the first failure, that unit's compiler output.
"""
import argparse
import os
import subprocess
import sys
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WINDOWS = sys.platform == 'win32'
XBE_SHA256 = '890b23438f510c2b716eadc0da98040dcd927059d63a292fbe11a557771b5aa3'
TARGET = 'x86_64-windows-gnu' if WINDOWS else 'x86_64-linux-gnu.2.35'
# As the CMake target: -O2 for the translated code, warnings off (generated sources).
FLAGS = ['-O2', '-g', '-w', '-fno-strict-aliasing', '-ffp-contract=off', '-msse2']
if not WINDOWS:
    FLAGS += ['-fPIC', '-fvisibility=hidden', '-ftls-model=initial-exec']
DEFINES = ['-DWIN32_LEAN_AND_MEAN', '-DNOMINMAX'] if WINDOWS else []


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--gen', type=Path, required=True)
    ap.add_argument('--zig', type=Path, required=True)
    ap.add_argument('--out', type=Path, default=ROOT / ('build/native/RelWithDebInfo/punisher_game.dll' if WINDOWS
                                                       else 'build/linux/punisher_game.so'))
    ap.add_argument('--obj', type=Path, default=ROOT / 'build/module_obj')
    ap.add_argument('--jobs', type=int, default=os.cpu_count() or 4)
    a = ap.parse_args()
    gen, obj = a.gen.resolve(), a.obj.resolve()
    obj.mkdir(parents=True, exist_ok=True)
    glue = obj / 'module_glue.c'
    subprocess.run([sys.executable, str(ROOT / 'tools/module_split/gen_module_glue.py'), '--gen', str(gen),
                    '--xbe-sha256', XBE_SHA256, '--out', str(glue)], check=True)
    units = sorted(p for p in gen.glob('*.c') if p.name != 'recomp_stubs_unresolved.c')
    units += [ROOT / 'src/module/module_main.c', glue]
    includes = [f'-I{gen}', f'-I{ROOT / "external/xboxrecomp/src"}', f'-I{ROOT / "external/xboxrecomp/include"}',
                f'-I{ROOT / "src/module"}']
    zig = str(a.zig.resolve())
    done, lock, failed = [0], threading.Lock(), []

    def compile_unit(src):
        out = obj / (src.stem + '.o')
        cmd = [zig, 'cc', '-target', TARGET, '-c', str(src), '-o', str(out), *FLAGS, *DEFINES, *includes]
        r = subprocess.run(cmd, capture_output=True, text=True)
        with lock:
            done[0] += 1
            if r.returncode:
                failed.append((src.name, r.stdout + r.stderr))
            print(f'[{done[0]}/{len(units)}] {src.name}{"  FAILED" if r.returncode else ""}', flush=True)
        return out

    with ThreadPoolExecutor(max_workers=a.jobs) as pool:
        objects = list(pool.map(compile_unit, units))
    if failed:
        name, output = failed[0]
        print(f'Compiling {name} failed:\n{output[-4000:]}', file=sys.stderr)
        return 1
    a.out.parent.mkdir(parents=True, exist_ok=True)
    link = [zig, 'cc', '-target', TARGET, '-shared', '-o', str(a.out), *map(str, objects)]
    link += ['-lm'] if not WINDOWS else []
    if not WINDOWS:
        link += ['-Wl,--no-undefined']
    r = subprocess.run(link, capture_output=True, text=True)
    if r.returncode:
        print('Linking the game module failed:\n' + (r.stdout + r.stderr)[-4000:], file=sys.stderr)
        return 1
    print(f'game module: {a.out}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
