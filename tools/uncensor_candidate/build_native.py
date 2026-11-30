"""Build the playable 78e46e4a source set plus the env-kill colour hook.

Usage: python tools/uncensor_candidate/build_native.py <private/test_evidence/NEW_DIR> <BASE_EVIDENCE_DIR> [OVERLAY_TABLES_VPP]

With OVERLAY_TABLES_VPP the archive is copied to NEW_DIR/overlay/tables.vpp and the
launcher selects it (PUNISHER_ASSET_OVERLAY) after checking its SHA-256;
--retail-tables keeps the disc archive.

BASE_EVIDENCE_DIR holds <name>.candidate / <name>.original snapshots and a
manifest.json (for example private/test_evidence/clock_conversion_native_01).
The normal executable, PDB and receipt are backed up first and restored, with
hash checks, whether or not the build succeeds. Root sources substituted for
the build are restored byte-for-byte. No generated title code is edited.
"""
from pathlib import Path
import hashlib, json, os, shutil, subprocess, sys

ROOT = Path(__file__).resolve().parents[2]
NAMES = ['punisher_probe.exe', 'punisher_probe.pdb', 'punisher_probe.exe.build.json']
FILES = {
    'renderer': 'src/renderer/d3d11_renderer.cpp',
    'executor': 'external/xboxrecomp/src/kernel/nv2a_pb_exec.c',
    'backend_header': 'external/xboxrecomp/src/kernel/nv2a_backend.h',
    'presenter': 'external/xboxrecomp/src/video/fb_present.c',
    'bridge': 'external/xboxrecomp/src/kernel/kernel_bridge.c',
}


def sha(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()


CONTROLLER_PACKAGE = ['DB-LICENSE.txt', 'SDL-LICENSE.txt', 'SDL2.dll', 'controllers.json', 'gamecontrollerdb.txt']
COMPILED_DIAGNOSTICS = ['src/runtime/controller_sdl.c', 'src/runtime/controller_sdl.h']


def add_presenter_overlay_hunk(pres):
    """Give an archived presenter (fb_present.c from before patch 50z
    fb-overlay-hooks) exactly that patch's wndproc hunk, so a candidate built
    from it still has the F1 menu. Returns True when it changed the file."""
    text = pres.read_bytes().decode('utf-8')
    if 'g_fb_overlay_wndproc' in text:
        return False
    anchor = 'static LRESULT CALLBACK fb_wndproc(HWND h, UINT m, WPARAM w, LPARAM l)'
    nl = '\r\n' if anchor + '\r\n{' in text else '\n'
    head = anchor + nl + '{' + nl
    assert text.count(head) == 1, 'presenter wndproc anchor'
    hunk = nl.join([
        '    /* An overlay (gpu_present.h) may take a message first: while an in-game',
        '     * menu is open its keys must not reach the game. Closing the window is',
        '     * never offered to it. */',
        '    if (g_fb_overlay_wndproc && m != WM_CLOSE && m != WM_DESTROY',
        '            && g_fb_overlay_wndproc(h, m, w, l))',
        '        return 0;', ''])
    pres.write_bytes(text.replace(head, head + hunk).encode('utf-8'))
    return True


def stage(out, base, native, overlay=None):
    """Make the candidate launchable exactly like the base playable build."""
    old = json.loads((base / 'native' / NAMES[2]).read_text())
    for p in COMPILED_DIAGNOSTICS:
        assert sha(ROOT / p) == old['diagnostic_source_sha256'][p], p
    rp = native / NAMES[2]
    receipt = json.loads(rp.read_text())
    receipt['raw_program_batches'] = old['raw_program_batches']
    receipt['diagnostic_source_sha256'] = {p: sha(ROOT / p) for p in old['diagnostic_source_sha256']}
    receipt['diagnostic_source_note'] = ('compiled controller_sdl.c/.h equal the base receipt; '
                                         'tools/controller_probe/check.py in the base receipt predates commit cfe8e0f')
    rp.write_text(json.dumps(receipt, indent=2))
    for f in CONTROLLER_PACKAGE:
        shutil.copy2(base / 'native' / f, native / f)
        assert sha(base / 'native' / f) == sha(native / f)
    for name in FILES:
        for kind in ('candidate', 'original'):
            shutil.copy2(base / f'{name}.{kind}', out / f'{name}.{kind}')
    s = (base / 'play_candidate.py').read_text()
    base_hash = sha(base / 'native' / NAMES[0])
    edits = [
        (base.name, out.name),
        (base_hash, sha(native / NAMES[0])),
        ("    parser.add_argument('--serial-pfb'",
         "    parser.add_argument('--retail-bw', action='store_true', help='Keep the retail black-and-white environmental-kill filter')\n"
         "    parser.add_argument('--serial-pfb'"),
        ("    if receipt.get('raw_program_batches') is not True:",
         "    if not receipt.get('uncensor_hook_sha256'):\n        raise ValueError('Env-kill colour hook receipt required')\n"
         "    if receipt.get('raw_program_batches') is not True:"),
        ("    env['PUNISHER_RAW_PROGRAM']='1'",
         "    env['PUNISHER_RAW_PROGRAM']='1'\n    env['PUNISHER_ENV_KILL_COLOR']='0' if args.retail_bw else '1'"),
    ]
    if overlay is not None:
        (out / 'overlay').mkdir()
        shutil.copy2(overlay, out / 'overlay' / 'tables.vpp')
        ov_hash = sha(out / 'overlay' / 'tables.vpp')
        assert ov_hash == sha(overlay)
        NL = chr(10)
        edits += [
            ("    parser.add_argument('--serial-pfb'",
             "    parser.add_argument('--retail-tables', action='store_true', help='Use the disc tables.vpp (no gore-patch blood)')" + NL
             + "    parser.add_argument('--serial-pfb'"),
            ("    env['PUNISHER_ENV_KILL_COLOR']='0' if args.retail_bw else '1'",
             "    env['PUNISHER_ENV_KILL_COLOR']='0' if args.retail_bw else '1'" + NL
             + "    if not args.retail_tables:" + NL
             + "        overlay = Path(__file__).resolve().parent / 'overlay'" + NL
             + "        if digest(overlay / 'tables.vpp') != '" + ov_hash + "':" + NL
             + "            raise ValueError('overlay tables.vpp hash mismatch')" + NL
             + "        env['PUNISHER_ASSET_OVERLAY'] = str(overlay)"),
        ]
    for a, b in edits:
        assert a in s, a
        s = s.replace(a, b)
    s = s.replace('"""Launch the native development build with the validated local play settings."""',
                  '"""Launch the base playable source set plus the env-kill colour hook '
                  '(full colour by default; --retail-bw keeps the filter)."""')
    (out / 'play_candidate.py').write_text(s)


def main():
    out = Path(sys.argv[1]).resolve()
    base = Path(sys.argv[2]).resolve()
    assert out.is_relative_to(ROOT / 'private/test_evidence') and base.is_relative_to(ROOT / 'private/test_evidence')
    out.mkdir(exist_ok=False)
    normal = ROOT / 'build/native/RelWithDebInfo'
    backup = out / 'normal_backup'
    backup.mkdir()
    for n in NAMES:
        shutil.copy2(normal / n, backup / n)
        assert sha(normal / n) == sha(backup / n)
    current = {name: (ROOT / path).read_bytes() for name, path in FILES.items()}
    overlay = Path(sys.argv[3]).resolve() if len(sys.argv) > 3 else None
    hook = {p: sha(ROOT / p) for p in ['src/patches/uncensored/env_kill_color.c',
                                       'src/patches/uncensored/env_kill_color.h',
                                       'src/patches/uncensored/asset_overlay.c',
                                       'src/patches/uncensored/asset_overlay.h',
                                       'src/ui/f1_menu.cpp',
                                       'src/ui/f1_menu_ui.cpp',
                                       'external/xboxrecomp/src/kernel/kernel_path.c',
                                       'private/native_probe/main.c']}
    manifest = dict(experiment='uncensor_env_kill_color', base=str(base),
                    normal_sha256=sha(normal / NAMES[0]),
                    root_sources={name: hashlib.sha256(b).hexdigest() for name, b in current.items()},
                    candidate_sources={name: sha(base / (name + '.candidate')) for name in FILES},
                    hook_sources=hook,
                    overlay=None if overlay is None else {str(overlay): sha(overlay)})
    (out / 'manifest.json').write_text(json.dumps(manifest, indent=2))
    ok = False
    try:
        for name, path in FILES.items():
            shutil.copyfile(base / (name + '.candidate'), ROOT / path)
        if add_presenter_overlay_hunk(ROOT / FILES['presenter']):
            manifest['presenter_overlay_hunk'] = sha(ROOT / FILES['presenter'])
            (out / 'manifest.json').write_text(json.dumps(manifest, indent=2))
        with (out / 'build.log').open('w') as log:
            subprocess.run(['cmake', '--build', 'build/native', '--config', 'RelWithDebInfo',
                            '--target', 'punisher_probe', '--parallel', '1'],
                           cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=1800)
        with (out / 'receipt.log').open('w') as log:
            subprocess.run([sys.executable, 'scripts/record_native_build.py', '--build-log', str(out / 'build.log'),
                            '--runtime-change', 'playable 78e46e4a source set + optional env-kill colour hook'],
                           cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=60)
        receipt = json.loads((normal / NAMES[2]).read_text())
        receipt['experiment_source_sha256'] = {FILES[n]: h for n, h in manifest['candidate_sources'].items()}
        receipt['uncensor_hook_sha256'] = hook
        (normal / NAMES[2]).write_text(json.dumps(receipt, indent=2))
        native = out / 'native'
        native.mkdir()
        for n in NAMES:
            shutil.copy2(normal / n, native / n)
        stage(out, base, native, overlay)
        print('candidate', sha(native / NAMES[0]), flush=True)
        ok = True
    finally:
        for name, path in FILES.items():
            (ROOT / path).write_bytes(current[name])
            os.utime(ROOT / path, None)
            assert hashlib.sha256((ROOT / path).read_bytes()).hexdigest() == manifest['root_sources'][name]
        for n in NAMES:
            shutil.copy2(backup / n, normal / n)
            assert sha(normal / n) == sha(backup / n)
        (out / 'restored.json').write_text(json.dumps(
            {'ok': ok, 'root_sources': manifest['root_sources'],
             'native': {n: sha(normal / n) for n in NAMES}}, indent=2))
        print('normal sources/exe/PDB/receipt restored', flush=True)


if __name__ == '__main__':
    main()
