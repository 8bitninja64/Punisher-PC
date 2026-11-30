"""Build the runtime without a disc: what CI and release builders run.

The disc-free half of scripts/setup_from_iso.py (docs/RELEASE_MODEL_TENCHU.md): the runtime
contains no game code, so it builds from the repository and the pinned dependencies alone.

    python scripts/build_runtime.py [--sources-only] [--tools DIR] [--jobs N]

 1. clone the pinned dependencies (dependencies.json) and apply the reviewed patch stacks;
 2. prepare the native host in runtime-only mode (no XBE needed: the game module carries the
    XBE's SHA-256 and the runtime refuses any other);
 3. Windows: configure and build punisher_probe (PUNISHER_GAME_MODULE), record its receipt,
    stage SDL2 and build the GP-JIT DLL (needs MSYS2's mingw64 gcc). Linux release runtimes
    are built in the Ubuntu 22.04 container instead (platform/linux/tools/build_linux_release.sh),
    which needs only step 1-2: pass --sources-only.
"""
import argparse
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'scripts'))
import setup_from_iso as setup  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--sources-only', action='store_true', help='dependencies, patches and host only')
    ap.add_argument('--tools', type=Path, default=ROOT.parent / '_Tools')
    ap.add_argument('--jobs', type=int, default=4)
    a = ap.parse_args()
    setup.fetch_deps()
    setup.run([setup.PY, 'scripts/apply_framework_patches.py'], log=ROOT / 'private/test_evidence/setup/patches.log')
    setup.step('framework patches', 'ok')
    setup.run([setup.PY, 'scripts/prepare_shader_sdk.py'], log=ROOT / 'private/test_evidence/setup/shader_sdk.log')
    setup.step('shader SDK patches', 'ok')
    setup.run([setup.PY, 'scripts/prepare_native_probe.py', '--runtime-only'],
              log=ROOT / 'private/test_evidence/setup/prepare.log')
    setup.step('native host', 'runtime-only')
    if a.sources_only:
        return 0
    if setup.LINUX:
        raise SystemExit('Linux release runtimes build in the container: platform/linux/tools/build_linux_release.sh')
    setup.build(a.jobs)
    setup.extras(a.tools)
    print('[runtime] done: build/native/RelWithDebInfo/punisher_probe.exe (no game code)')
    return 0


if __name__ == '__main__':
    sys.exit(main())
