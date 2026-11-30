"""Build the GP audio JIT shared object for the native Linux build.

The Linux counterpart of build_gp_jit.py: the same xemu donor sources and
transport, linked against xemu's official dsp56300 v0.1.3 release for
x86_64-unknown-linux-gnu (hash-pinned below). The result is staged as
build/linux/audio/punisher_gp_jit.so with a receipt that
play_native_linux.py verifies; without it Linux plays with the xemu C
interpreter, as Windows does with --gp-dsp.

    python3 scripts/build_gp_jit_linux.py --archive PATH/dsp56300-0.1.3-x86_64-unknown-linux-gnu.tar.gz
"""
import argparse
import json
from pathlib import Path
import shutil
import subprocess
import tarfile

from benchmark_checkpoint import ROOT, digest

ARCHIVE_NAME = 'dsp56300-0.1.3-x86_64-unknown-linux-gnu.tar.gz'
ARCHIVE_SHA256 = '04aff4e070913205a7913d8d8a6076f99150c347d21df584b76b436ed5170fc8'  # GitHub release asset digest
DONOR_PIN = 'aa54c34cae1c09410d74c69a44210a9867fe2d16'


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--archive', type=Path, default=ROOT.parent / '_Tools/dsp56300-0.1.3' / ARCHIVE_NAME)
    ap.add_argument('--compiler', default='gcc')
    args = ap.parse_args()
    archive = args.archive.resolve(strict=True)
    if digest(archive) != ARCHIVE_SHA256:
        raise ValueError('JIT archive hash mismatch')
    donor = ROOT / 'external/xemu-reference'
    if subprocess.check_output(['git', '-C', str(donor), 'rev-parse', 'HEAD'], text=True).strip() != DONOR_PIN:
        raise ValueError('Wrong donor')
    subprocess.run(['git', '-C', str(donor), 'diff', '--exit-code', 'HEAD', '--', 'hw/xbox/mcpx/apu/dsp'], check=True)
    out = ROOT / 'build/linux/audio'
    unpacked = out / 'dsp56300-0.1.3'
    if unpacked.exists():
        shutil.rmtree(unpacked)
    unpacked.mkdir(parents=True)
    with tarfile.open(archive) as tar:
        tar.extractall(unpacked, filter='data')
    headers = list(unpacked.rglob('include/dsp56300.h'))
    libraries = list(unpacked.rglob('lib/libdsp56300_emu_ffi.a'))
    if len(headers) != 1 or len(libraries) != 1:
        raise ValueError('Unexpected release layout')
    source = donor / 'hw/xbox/mcpx/apu/dsp'
    compat = ROOT / 'tools/xemu_dsp_probe/compat'
    files = [ROOT / 'src/audio_gp_transport.c', ROOT / 'src/audio_gp_api.c', ROOT / 'tools/audio_gp_probe/jit_backend_select.c',
             *[source / p for p in ('dsp.c', 'dsp_c.c', 'dsp_jit.c', 'dsp_dma.c', 'interp/dsp_cpu.c', 'interp/debug.c')]]
    so = out / 'punisher_gp_jit.so'
    command = [args.compiler, '-std=gnu11', '-O2', '-g', '-shared', '-fPIC', '-w',
               '-DPUNISHER_GP_BACKEND_NAME="xemu-jit-0.1.3"',
               '-I' + str(compat), '-I' + str(source), '-I' + str(source / 'interp'), '-I' + str(ROOT / 'src'),
               '-I' + str(ROOT / 'external/xboxrecomp/src/apu'), '-I' + str(headers[0].parent),
               '-include', str(compat / 'qemu/osdep.h'), *map(str, files), str(libraries[0]),
               '-lpthread', '-ldl', '-lm', '-o', str(so)]
    (out / 'gp_jit_command.json').write_text(json.dumps(command, indent=2) + '\n')
    with (out / 'gp_jit_build.log').open('w') as log:
        p = subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, timeout=300)
    inputs = [Path(__file__), *files, ROOT / 'src/audio_gp_transport.h', *[q for q in compat.rglob('*') if q.is_file()]]
    report = dict(exit_code=p.returncode, donor_commit=DONOR_PIN, jit_tag='v0.1.3', archive_sha256=ARCHIVE_SHA256,
                  compiler=subprocess.check_output([args.compiler, '--version'], text=True),
                  source_sha256={str(q.relative_to(ROOT)): digest(q) for q in inputs}, native_runtime_modified=False)
    if p.returncode == 0:
        report['so_sha256'] = digest(so)
    so.with_suffix('.so.build.json').write_text(json.dumps(report, indent=2) + '\n')
    print(json.dumps({k: v for k, v in report.items() if k != 'source_sha256'}, indent=2))
    return p.returncode


if __name__ == '__main__':
    raise SystemExit(main())
