"""One command from the user's Xbox ISO to a playable native build.

Usage (project root):
    python scripts/setup_from_iso.py [--iso PATH] [--tools DIR] [--jobs N]     (Windows, PowerShell)
    python3 scripts/setup_from_iso.py [--iso PATH] [--tools DIR] [--jobs N]    (Linux)

The ISO is the only game input. Steps, each skipped when its verified result
already exists, so the command can be re-run safely:

 1. check host tools (git, cmake, Python 3.12, capstone 5.0.7, and Visual Studio
    2022 C++ on Windows or gcc/g++, ninja, pkg-config with SDL2, libepoxy and
    OpenSSL on Linux)
 2. read default.xbe straight from the ISO and require the supported SHA-256
 3. clone the pinned open-source dependencies the build uses (dependencies.json)
 4. extract the ISO to private/extracted and verify every byte against it
 5. apply the reviewed framework patch stack
 6. analyse the XBE and generate the recompiled C (private/generated)
 7. prepare the hash-gated native host
 8. configure and build punisher_probe (Windows) or punisher_linux
    (platform/linux) with the game module punisher_game.dll / .so (the
    translated code), then record the build receipt
 9. build the uncensor overlay from the ISO (pinned hashes)
10. extras: the GP-JIT audio (the dsp56300 0.1.3 release) and SDL2 for
    controllers. Copies in --tools (default ../_Tools) are used when present;
    otherwise scripts/fetch_pinned.py downloads the pinned, hash-checked
    official releases into build/downloads. Windows also needs MSYS2's mingw64
    gcc (in --tools or C:\\msys64) for the JIT DLL; without it the game plays
    with --gp-dsp, and setup prints how to install it. Linux uses the system
    gcc and SDL2 with the pinned controller mapping database.

Writes private/setup_receipt.json. Never modifies the ISO. Downloads only the
pinned git dependencies and the pinned release files above.
"""
from pathlib import Path
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
PY = sys.executable
EXPECTED_XBE = '890b23438f510c2b716eadc0da98040dcd927059d63a292fbe11a557771b5aa3'
DEFAULT_ISO = ROOT / 'Punisher, The (USA).iso'
GEN = ROOT / 'private/generated/xboxrecomp'
LINUX = sys.platform.startswith('linux')
# A release package (scripts/package_release.py): the generator ships already patched,
# so there is no git, no dependency clone and no patch step.
PACKAGED = (ROOT / 'PACKAGED.json').is_file()
EXE = ROOT / ('build/linux/punisher_linux' if LINUX else 'build/native/RelWithDebInfo/punisher_probe.exe')
OVERLAY = ROOT / 'private/uncensor_assets/overlay'
# Dependencies the build reads; the other dependencies.json entries are research references.
BUILD_DEPS = {
    'xboxrecomp': dict(path='external/xboxrecomp'),
    'XboxXBERecomp': dict(path='external/XboxXBERecomp'),
    'xemu-reference': dict(path='external/xemu-reference', sparse='hw/xbox/mcpx/apu/dsp'),
    'imgui': dict(path='external/imgui'),   # in-game F1 menu
}

receipt = dict(started=time.strftime('%Y-%m-%dT%H:%M:%S'), steps=[])


def sha(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    return h.hexdigest()


def step(name, status, **detail):
    receipt['steps'].append(dict(step=name, status=status, **detail))
    print(f'[setup] {name}: {status}' + (f" {detail.get('note', '')}" if detail.get('note') else ''), flush=True)


def run(cmd, cwd=ROOT, log=None, **kw):
    if log:
        log.parent.mkdir(parents=True, exist_ok=True)
        with open(log, 'w', encoding='utf-8') as f:
            subprocess.run(cmd, cwd=cwd, stdout=f, stderr=subprocess.STDOUT, check=True, **kw)
    else:
        subprocess.run(cmd, cwd=cwd, check=True, **kw)


def git(*args, cwd=ROOT):
    return subprocess.run(['git', *args], cwd=cwd, capture_output=True, text=True, check=True).stdout.strip()


def check_tools():
    missing = [t for t in ('git', 'cmake') if shutil.which(t) is None]
    if LINUX:
        # Distributions ship newer Pythons; the generated tree hash recorded
        # in the receipt is what shows the output identical to Windows.
        if sys.version_info[:2] < (3, 12):
            missing.append('Python 3.12 or newer (running %d.%d)' % sys.version_info[:2])
    elif sys.version_info[:2] != (3, 12):
        missing.append('Python 3.12 (running %d.%d)' % sys.version_info[:2])
    try:
        import capstone
        if capstone.__version__ != '5.0.7':
            missing.append('capstone==5.0.7 (found %s)' % capstone.__version__)
    except ImportError:
        missing.append('capstone==5.0.7 (pip install capstone==5.0.7)')
    if LINUX:
        missing += [t for t in ('gcc', 'g++', 'ninja', 'pkg-config', 'meson', 'glslangValidator', 'curl')
                    if shutil.which(t) is None]
        if shutil.which('pkg-config'):
            for module, package in (('sdl2', 'libsdl2-dev'), ('epoxy', 'libepoxy-dev'), ('openssl', 'libssl-dev'),
                                    ('vulkan', 'libvulkan-dev')):
                if subprocess.run(['pkg-config', '--exists', module]).returncode:
                    missing.append(f'{module} development files ({package})')
    else:
        vswhere = Path(os.environ.get('ProgramFiles(x86)', r'C:\Program Files (x86)')) / 'Microsoft Visual Studio/Installer/vswhere.exe'
        vs = vswhere.exists() and subprocess.run(
            [str(vswhere), '-products', '*', '-version', '[17,18)', '-requires', 'Microsoft.VisualStudio.Component.VC.Tools.x86.x64', '-property', 'installationPath'],
            capture_output=True, text=True).stdout.strip()
        if not vs:
            missing.append('Visual Studio 2022 with C++ x64 tools')
    if missing:
        raise SystemExit('Missing host tools: ' + '; '.join(missing) + '\n' + install_hint())
    step('host tools', 'ok')


def install_hint():
    """One command that installs everything setup needs, for the common distributions."""
    if not LINUX:
        return ('Install: Git, CMake and Python 3.12 (winget install Git.Git Kitware.CMake Python.Python.3.12), '
                'Visual Studio 2022 Community with "Desktop development with C++", then: '
                'py -3.12 -m pip install capstone==5.0.7')
    return ('Install, then re-run setup:\n'
            '  Debian/Ubuntu: sudo apt install git cmake gcc g++ ninja-build pkg-config meson glslang-tools curl '
            'libsdl2-dev libepoxy-dev libssl-dev libvulkan-dev python3-pip\n'
            '  Fedora: sudo dnf install git cmake gcc gcc-c++ ninja-build pkgconf meson glslang curl SDL2-devel '
            'libepoxy-devel openssl-devel vulkan-loader-devel vulkan-headers python3-pip\n'
            '  Arch: sudo pacman -S --needed git cmake gcc ninja pkgconf meson glslang curl sdl2 libepoxy openssl '
            'vulkan-icd-loader vulkan-headers python-pip\n'
            '  then: python3 -m pip install capstone==5.0.7 (in a venv if your distribution requires one)')


def check_iso(iso):
    sys.path.insert(0, str(ROOT / 'tools/uncensor_candidate'))
    sys.path.insert(0, str(ROOT / 'external/xboxrecomp'))
    from make_overlay import read_iso_file
    got = hashlib.sha256(read_iso_file(iso, 'default.xbe')).hexdigest()
    if got != EXPECTED_XBE:
        raise SystemExit(f'Unsupported disc: default.xbe {got[:16]}..., expected The Punisher (USA) {EXPECTED_XBE[:16]}...')
    step('ISO', 'ok', note='default.xbe matches the supported USA release')


def fetch_deps():
    if PACKAGED:
        if not (ROOT / 'external/xboxrecomp/tools/recomp').is_dir():
            raise SystemExit('The package is incomplete (external/xboxrecomp); extract the release again')
        step('dependency xboxrecomp', 'packaged')
        return
    pins = json.loads((ROOT / 'dependencies.json').read_text())
    for name, spec in BUILD_DEPS.items():
        pin, path = pins[name], ROOT / spec['path']
        if not path.exists():
            if spec.get('sparse'):
                run(['git', 'clone', '--filter=blob:none', '--no-checkout', '--sparse', pin['url'], str(path)])
                run(['git', '-C', str(path), 'sparse-checkout', 'set', spec['sparse']])
            else:
                run(['git', 'clone', '--filter=blob:none', '--no-checkout', pin['url'], str(path)])
            run(['git', '-C', str(path), '-c', 'advice.detachedHead=false', 'checkout', pin['commit']])
            state = 'cloned'
        else:
            state = 'present'
        if git('rev-parse', 'HEAD', cwd=path) != pin['commit']:
            raise SystemExit(f'{spec["path"]} is not at the pinned commit {pin["commit"]}')
        step(f'dependency {name}', state, commit=pin['commit'])


def extract(iso):
    target = ROOT / 'private/extracted'
    if not (target / 'default.xbe').exists():
        if target.exists() and any(target.iterdir()):
            raise SystemExit('private/extracted exists but is incomplete; move it aside and re-run')
        run([PY, '-m', 'tools.xiso', 'unpack', str(iso), '-o', str(target)], cwd=ROOT / 'external/xboxrecomp',
            log=ROOT / 'private/test_evidence/setup/extract.log')
        state = 'extracted'
    else:
        state = 'present'
    run([PY, 'scripts/verify_extraction.py', '--iso', str(iso)], log=ROOT / 'private/test_evidence/setup/verify_extraction.log')
    if sha(target / 'default.xbe') != EXPECTED_XBE:
        raise SystemExit('extracted default.xbe hash mismatch')
    step('extract + verify', state, note='every file byte-compared with the ISO')


def generate():
    run([PY, 'scripts/apply_framework_patches.py'], log=ROOT / 'private/test_evidence/setup/patches.log')
    step('framework patches', 'ok')
    # The shader generator SDK has its own reviewed stack (MSVC __int128
    # portability and the wide-index/texture-validation fixes).
    run([PY, 'scripts/prepare_shader_sdk.py'], log=ROOT / 'private/test_evidence/setup/shader_sdk.log')
    step('shader SDK patches', 'ok')
    if not any(GEN.glob('*.c')):
        run([PY, 'scripts/analyze_xboxrecomp.py', '--generate'], log=ROOT / 'private/test_evidence/setup/generate.log')
        state = 'generated'
    else:
        state = 'present'
    files = sorted(GEN.glob('*.c'))
    h = hashlib.sha256()
    lf = hashlib.sha256()   # line-ending independent: Windows writes CRLF, Linux LF
    for p in files:
        h.update(p.name.encode() + b'\0' + bytes.fromhex(sha(p)))
        lf.update(p.name.encode() + b'\0' + hashlib.sha256(p.read_bytes().replace(b'\r\n', b'\n')).digest())
    step('recompiled C', state, files=len(files), tree_sha256=h.hexdigest(), tree_sha256_lf=lf.hexdigest())
    # Also writes strict_stubs.c, which the Linux build links too.
    run([PY, 'scripts/prepare_native_probe.py'], log=ROOT / 'private/test_evidence/setup/prepare.log')
    step('native host', 'ok')


def build_linux(jobs):
    logs = ROOT / 'private/test_evidence/setup'
    # The Windows D3D11 renderer runs on Linux through DXVK-native and
    # vkd3d-shader (docs/LINUX_DXVK.md): pinned, built once into build/linux-deps.
    run(['bash', 'platform/linux/tools/setup_dxvk_deps.sh'], log=logs / 'dxvk_deps.log')
    step('DXVK renderer dependencies', 'ok')
    # The translated code is the game module punisher_game.so (docs/RELEASE_MODEL_TENCHU.md).
    generator = [] if (ROOT / 'build/linux/CMakeCache.txt').exists() else ['-G', 'Ninja']
    run(['cmake', '-S', 'platform/linux', '-B', 'build/linux', *generator, '-DCMAKE_BUILD_TYPE=RelWithDebInfo',
         '-DPUNISHER_GAME_MODULE=ON'], log=logs / 'configure_linux.log')
    run(['ninja', '-C', 'build/linux', '-j', str(jobs), 'punisher_linux'], log=logs / 'build_linux.log')
    patches = sorted((ROOT / 'patches/xboxrecomp').glob('*.patch'))
    build_receipt = dict(sha256=sha(EXE), platform='linux',
                         compiler=subprocess.run(['gcc', '--version'], capture_output=True, text=True).stdout.splitlines()[0],
                         framework_commit=git('rev-parse', 'HEAD', cwd=ROOT / 'external/xboxrecomp'),
                         framework_patch_hashes={p.name: sha(p) for p in patches},
                         project_commit=git('rev-parse', 'HEAD'),
                         recorded=time.strftime('%Y-%m-%dT%H:%M:%S'))
    module = EXE.parent / 'punisher_game.so'
    if module.is_file():
        build_receipt['game_module'] = dict(file=module.name, sha256=sha(module))
    EXE.with_name(EXE.name + '.build.json').write_text(json.dumps(build_receipt, indent=2) + '\n')
    step('native build', 'ok', exe_sha256=build_receipt['sha256'], target='punisher_linux')


def build(jobs):
    if LINUX:
        return build_linux(jobs)
    logs = ROOT / 'private/test_evidence/setup'
    # The translated code is the game module punisher_game.dll (docs/RELEASE_MODEL_TENCHU.md).
    generator = [] if (ROOT / 'build/native/CMakeCache.txt').exists() else ['-G', 'Visual Studio 17 2022', '-A', 'x64']
    run(['cmake', '-S', '.', '-B', 'build/native', *generator, '-DPUNISHER_GAME_MODULE=ON'], log=logs / 'configure.log')
    run(['cmake', '--build', 'build/native', '--config', 'RelWithDebInfo', '--target', 'punisher_probe',
         '--parallel', str(jobs), '--', '/nr:false'], log=logs / 'build.log')
    run([PY, 'scripts/record_native_build.py', '--build-log', str(logs / 'build.log'),
         '--runtime-change', 'setup_from_iso build'], log=logs / 'record.log')
    module = EXE.parent / 'punisher_game.dll'
    step('native build', 'ok', exe_sha256=sha(EXE), game_module_sha256=sha(module) if module.is_file() else None)


def overlay(iso):
    if (OVERLAY / 'tables.vpp').exists():
        sys.path.insert(0, str(ROOT / 'tools/uncensor_candidate'))
        from make_overlay import PATCHED_TABLES_VPP
        if sha(OVERLAY / 'tables.vpp') != PATCHED_TABLES_VPP:
            raise SystemExit(f'{OVERLAY} holds an unexpected tables.vpp')
        state = 'present'
    else:
        run([PY, 'tools/uncensor_candidate/make_overlay.py', '--iso', str(iso), '--out', str(OVERLAY)])
        state = 'built'
    step('uncensor overlay', state, path=str(OVERLAY))


def mingw_gcc(tools):
    """MSYS2's mingw64 gcc (the dsp56300 Windows release is a windows-gnu build)."""
    for base in (tools / 'msys64', Path(os.environ.get('SystemDrive', 'C:') + '/msys64'), Path('C:/msys64')):
        gcc = base / 'mingw64/bin/gcc.exe'
        if gcc.exists():
            return gcc
    return None


def gp_archive(tools, name, local):
    """The pinned dsp56300 release: the --tools copy when present, else downloaded."""
    from fetch_pinned import fetch
    return local if local.exists() else fetch(name)


def extras_linux(tools):
    step('SDL controllers', 'system', note='system SDL2; the launcher points it at the pinned gamecontrollerdb.txt')
    staged = ROOT / 'build/linux/audio/punisher_gp_jit.so'
    if staged.exists() and staged.with_suffix('.so.build.json').exists():
        step('GP-JIT audio', 'present')
        return
    archive = gp_archive(tools, 'dsp56300-linux', tools / 'dsp56300-0.1.3/dsp56300-0.1.3-x86_64-unknown-linux-gnu.tar.gz')
    run([PY, 'scripts/build_gp_jit_linux.py', '--archive', str(archive)],
        log=ROOT / 'private/test_evidence/setup/gp_jit_linux.log')
    step('GP-JIT audio', 'built')


def extras(tools):
    if LINUX:
        return extras_linux(tools)
    sdl = tools / 'msys64/mingw64/bin/SDL2.dll'
    if not sdl.exists():
        from fetch_pinned import sdl2_windows_dll
        sdl = sdl2_windows_dll()
    run([PY, 'scripts/stage_controllers.py', str(EXE.parent), '--dll', str(sdl)],
        log=ROOT / 'private/test_evidence/setup/controllers.log')
    step('SDL controllers', 'staged', dll=str(sdl))
    staged = ROOT / 'build/native/audio/punisher_gp_jit.dll'
    if staged.exists():
        step('GP-JIT audio', 'present')
        return
    gcc = mingw_gcc(tools)
    if gcc is None:
        step('GP-JIT audio', 'skipped', note='needs MSYS2 gcc: winget install MSYS2.MSYS2, then in the "MSYS2 MINGW64" '
             'shell: pacman -S --needed mingw-w64-x86_64-gcc; re-run setup. Until then play_native.py uses --gp-dsp')
        return
    archive = gp_archive(tools, 'dsp56300-windows', tools / 'dsp56300-0.1.3/dsp56300-0.1.3-x86_64-pc-windows-gnu.tar.gz')
    name = 'setup_gp_jit_' + time.strftime('%Y%m%d_%H%M%S')
    run([PY, 'scripts/build_gp_jit.py', '--name', name, '--archive', str(archive), '--compiler', str(gcc)],
        log=ROOT / 'private/test_evidence/setup/gp_jit.log')
    run([PY, 'scripts/stage_gp_backend.py', str(ROOT / 'private/test_evidence' / name / 'punisher_gp_jit.dll')])
    step('GP-JIT audio', 'built', compiler=str(gcc))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--iso', type=Path, default=DEFAULT_ISO)
    ap.add_argument('--tools', type=Path, default=ROOT.parent / '_Tools')
    ap.add_argument('--jobs', type=int, default=2)
    a = ap.parse_args()
    iso = a.iso.resolve()
    if not iso.is_file():
        raise SystemExit(f'ISO not found: {iso}')
    iso_stat = (iso.stat().st_size, iso.stat().st_mtime_ns)
    check_tools()
    fetch_deps()          # the ISO reader lives in external/xboxrecomp
    check_iso(iso)
    extract(iso)
    generate()
    build(a.jobs)
    overlay(iso)
    extras(a.tools)
    if (iso.stat().st_size, iso.stat().st_mtime_ns) != iso_stat:
        raise SystemExit('ISO changed during setup')
    receipt['finished'] = time.strftime('%Y-%m-%dT%H:%M:%S')
    receipt['iso'] = dict(name=iso.name, size=iso_stat[0])
    receipt['platform'] = 'linux' if LINUX else 'windows'
    out = ROOT / 'private/setup_receipt.json'
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(receipt, indent=2))
    launcher = 'python3 scripts/play_native_linux.py' if LINUX else 'python scripts/play_native.py'
    print(f'[setup] done. Play: {launcher}   (receipt: private/setup_receipt.json)')


if __name__ == '__main__':
    main()
