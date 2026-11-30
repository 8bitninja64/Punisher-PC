"""Build the two-stage submit candidate on the playable source set.

Usage: python tools/two_stage_submit/build_native.py <private/test_evidence/NEW_DIR> <BASE_EVIDENCE_DIR> [OVERLAY_TABLES_VPP]

Same procedure as tools/uncensor_candidate/build_native.py: the base
(<name>.candidate snapshots, e.g. private/test_evidence/clock_conversion_native_01)
supplies executor, backend header, presenter and bridge; the renderer is the base
renderer transformed by tools/two_stage_submit/prepare_renderer.py. The normal
executable, PDB and receipt are backed up and restored with hash checks whether
or not the build succeeds; substituted root sources are restored byte-for-byte.

The executable contains both paths. PUNISHER_SUBMIT_THREAD=0 (inline) is the
legacy single-thread order; =1 selects the submit thread. The staged launcher
selects the submit thread and offers --inline-submit as its rollback.
"""
from pathlib import Path
import hashlib, json, os, shutil, subprocess, sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'tools/uncensor_candidate'))
import build_native as uncensor  # noqa: E402  (reuses its staging exactly)

NAMES, FILES, sha = uncensor.NAMES, uncensor.FILES, uncensor.sha
TOOL = ['tools/two_stage_submit/prepare_renderer.py', 'tools/two_stage_submit/build_native.py',
        'src/renderer/draw_packet.h']


def launcher_edits(out):
    s = (out / 'play_candidate.py').read_text()
    edits = [
        ("    parser.add_argument('--serial-pfb'",
         "    parser.add_argument('--inline-submit', action='store_true', help='Rollback: legacy single-thread D3D11 submission (same executable)')\n"
         "    parser.add_argument('--serial-pfb'"),
        ("    if not receipt.get('uncensor_hook_sha256'):",
         "    if not receipt.get('two_stage_submit_sha256'):\n        raise ValueError('Two-stage submit receipt required')\n"
         "    if not receipt.get('uncensor_hook_sha256'):"),
        ("    env['PUNISHER_RAW_PROGRAM']='1'\n",
         "    env['PUNISHER_RAW_PROGRAM']='1'\n    env['PUNISHER_SUBMIT_THREAD']='0' if args.inline_submit else '1'\n"),
        # The compiled uncensor hooks default to the overlay when the variable is
        # unset, so --retail-tables must say retail explicitly.
        ("    if not args.retail_tables:\n",
         "    env['PUNISHER_ASSET_OVERLAY']='0'  # explicit retail: hooks now default to the uncensored overlay when unset\n    if not args.retail_tables:\n"),
    ]
    for a, b in edits:
        assert s.count(a) == 1, a
        s = s.replace(a, b)
    s = s.replace("'Executable differs from qualified clock candidate'", "'Executable differs from the two-stage submit candidate'")
    (out / 'play_candidate.py').write_text(s)


def main():
    out = Path(sys.argv[1]).resolve()
    base = Path(sys.argv[2]).resolve()
    assert out.is_relative_to(ROOT / 'private/test_evidence') and base.is_relative_to(ROOT / 'private/test_evidence')
    overlay = Path(sys.argv[3]).resolve() if len(sys.argv) > 3 else None
    out.mkdir(exist_ok=False)
    renderer = out / 'renderer.two_stage'
    subprocess.run([sys.executable, str(ROOT / TOOL[0]), str(base / 'renderer.candidate'), str(renderer)], check=True)
    normal = ROOT / 'build/native/RelWithDebInfo'
    backup = out / 'normal_backup'
    backup.mkdir()
    for n in NAMES:
        shutil.copy2(normal / n, backup / n)
        assert sha(normal / n) == sha(backup / n)
    current = {name: (ROOT / path).read_bytes() for name, path in FILES.items()}
    sources = {name: base / (name + '.candidate') for name in FILES}
    sources['renderer'] = renderer
    hook = {p: sha(ROOT / p) for p in ['src/patches/uncensored/env_kill_color.c', 'src/patches/uncensored/env_kill_color.h',
                                       'src/patches/uncensored/asset_overlay.c', 'src/patches/uncensored/asset_overlay.h',
                                       'external/xboxrecomp/src/kernel/kernel_path.c', 'private/native_probe/main.c']}
    tool = {p: sha(ROOT / p) for p in TOOL}
    manifest = dict(experiment='two_stage_submit', base=str(base), normal_sha256=sha(normal / NAMES[0]),
                    root_sources={name: hashlib.sha256(b).hexdigest() for name, b in current.items()},
                    candidate_sources={name: sha(p) for name, p in sources.items()},
                    base_renderer_sha256=sha(base / 'renderer.candidate'), two_stage_tool=tool, hook_sources=hook,
                    overlay=None if overlay is None else {str(overlay): sha(overlay)})
    (out / 'manifest.json').write_text(json.dumps(manifest, indent=2))
    ok = False
    try:
        for name, path in FILES.items():
            shutil.copyfile(sources[name], ROOT / path)
        # Keep the F1 menu: the archived presenter predates patch 50z.
        uncensor.add_presenter_overlay_hunk(ROOT / FILES['presenter'])
        with (out / 'build.log').open('w') as log:
            subprocess.run(['cmake', '--build', 'build/native', '--config', 'RelWithDebInfo',
                            '--target', 'punisher_probe', '--parallel', '1'],
                           cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=1800)
        with (out / 'receipt.log').open('w') as log:
            subprocess.run([sys.executable, 'scripts/record_native_build.py', '--build-log', str(out / 'build.log'),
                            '--runtime-change', 'playable 78e46e4a source set + two-stage D3D11 submit (opt-in PUNISHER_SUBMIT_THREAD) + optional env-kill colour hook'],
                           cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True, timeout=60)
        receipt = json.loads((normal / NAMES[2]).read_text())
        receipt['experiment_source_sha256'] = {FILES[n]: h for n, h in manifest['candidate_sources'].items()}
        receipt['uncensor_hook_sha256'] = hook
        receipt['two_stage_submit_sha256'] = tool
        (normal / NAMES[2]).write_text(json.dumps(receipt, indent=2))
        native = out / 'native'
        native.mkdir()
        for n in NAMES:
            shutil.copy2(normal / n, native / n)
        uncensor.stage(out, base, native, overlay)
        shutil.copy2(renderer, out / 'renderer.candidate')
        assert sha(out / 'renderer.candidate') == manifest['candidate_sources']['renderer']
        launcher_edits(out)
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
