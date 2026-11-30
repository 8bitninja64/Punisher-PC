"""Build the game module from the player's disc: ISO -> punisher_game.dll / .so.

The game's first start runs this (Tenchu Z / Blitz release model, docs/RELEASE_MODEL_TENCHU.md):
the runtime contains no game code, and this translates default.xbe from the player's own
disc and compiles it with Zig. No Visual Studio, CMake or system compiler is needed.

    python scripts/make_module.py --iso PATH [--out FILE] [--tools DIR] [--jobs N]
    (Linux: python3)

Steps, each skipped when its verified result already exists:
 1. the disc: default.xbe must be the supported USA release (read straight from the ISO);
 2. the pinned generator (external/xboxrecomp) with the reviewed patch stack;
 3. extract the ISO to private/extracted and byte-compare every file with it;
 4. translate default.xbe to C (private/generated/xboxrecomp);
 5. compile with Zig 0.17.0 (from --tools, else downloaded and hash-checked);
 6. the uncensor overlay, built from the ISO;
 7. the module's receipt (punisher_game.dll.build.json), which the launchers check.
"""
import argparse
import json
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))
import setup_from_iso as setup  # noqa: E402
from fetch_pinned import zig_executable  # noqa: E402

WINDOWS = sys.platform == 'win32'
DEFAULT_OUT = ROOT / ('build/native/RelWithDebInfo/punisher_game.dll' if WINDOWS else 'build/linux/punisher_game.so')


def translate():
    if not setup.PACKAGED:   # a package ships the generator already patched
        setup.run([setup.PY, 'scripts/apply_framework_patches.py'], log=ROOT / 'private/test_evidence/setup/patches.log')
        setup.step('framework patches', 'ok')
    if not any(setup.GEN.glob('*.c')):
        setup.run([setup.PY, 'scripts/analyze_xboxrecomp.py', '--generate'],
                  log=ROOT / 'private/test_evidence/setup/generate.log')
        state = 'translated'
    else:
        state = 'present'
    setup.step('game code', state, files=len(list(setup.GEN.glob('*.c'))))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--iso', type=Path, default=setup.DEFAULT_ISO)
    ap.add_argument('--out', type=Path, default=DEFAULT_OUT)
    ap.add_argument('--tools', type=Path, default=ROOT / 'tools' if setup.PACKAGED else ROOT.parent / '_Tools')
    ap.add_argument('--jobs', type=int, default=0, help='parallel compiles (default: all cores)')
    a = ap.parse_args()
    started = time.time()
    iso = a.iso.resolve()
    if not iso.is_file():
        raise SystemExit(f'Disc image not found: {iso}')
    try:
        import capstone
        if capstone.__version__ != '5.0.7':
            raise ImportError
    except ImportError:
        raise SystemExit('Needs capstone 5.0.7: python -m pip install capstone==5.0.7')
    print('The Punisher: compiling the game code from your disc. This is done once.', flush=True)
    setup.fetch_deps()
    setup.check_iso(iso)
    setup.extract(iso)
    translate()
    zig = zig_executable(a.tools if a.tools.is_dir() else None)
    version = subprocess.run([str(zig), 'version'], capture_output=True, text=True).stdout.strip()
    setup.step('compiler', 'ok', zig=str(zig), version=version)
    out = a.out.resolve()
    jobs = ['--jobs', str(a.jobs)] if a.jobs else []
    setup.run([setup.PY, 'tools/module_split/compile_module.py', '--gen', str(setup.GEN), '--zig', str(zig),
               '--out', str(out), '--obj', str(ROOT / 'build/module_obj'), *jobs],
              log=ROOT / 'private/test_evidence/setup/module_build.log')
    receipt = dict(sha256=setup.sha(out), xbe_sha256=setup.EXPECTED_XBE, compiler=f'zig {version}',
                   generator_patches={p.name: setup.sha(p) for p in sorted((ROOT / 'patches/xboxrecomp').glob('*.patch'))},
                   project_commit=(json.loads((ROOT / 'PACKAGED.json').read_text())['commit'] if setup.PACKAGED
                                   else setup.git('rev-parse', 'HEAD')),
                   recorded=time.strftime('%Y-%m-%dT%H:%M:%S'))
    out.with_name(out.name + '.build.json').write_text(json.dumps(receipt, indent=2) + '\n')
    setup.step('game module', 'built', path=str(out), sha256=receipt['sha256'])
    setup.overlay(iso)
    print(f'[module] done in {time.time() - started:.0f} s: {out}', flush=True)
    return 0


if __name__ == '__main__':
    sys.exit(main())
