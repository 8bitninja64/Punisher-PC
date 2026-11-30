"""Record the completed local build's binaries, source inputs and tool settings."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import subprocess
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build-log', type=Path, required=True)
    parser.add_argument('--runtime-change', required=True)
    args = parser.parse_args()
    if not args.build_log.is_file():
        raise ValueError('Completed build log is required')
    build = ROOT/'build/native'
    exe = build/'RelWithDebInfo/punisher_probe.exe'
    ns = {'m': 'http://schemas.microsoft.com/developer/msbuild/2003'}
    tree = ET.parse(build/'punisher_probe.vcxproj')
    groups = [g for g in tree.findall('m:ItemDefinitionGroup', ns)
              if 'RelWithDebInfo|x64' in g.get('Condition', '')]
    if len(groups) != 1:
        raise ValueError('Ambiguous native build configuration')
    options = {e.tag.split('}')[-1]: e.text for e in groups[0].find('m:ClCompile', ns)}
    directories = ['src', 'cmake', 'private/generated/xboxrecomp', 'private/native_probe',
                   'tools/xemu_dsp_probe', 'external/xemu-reference/hw/xbox/mcpx/apu/dsp',
                   'external/xboxrecomp/src/apu', 'build/native/generated/dsp_ifcc']
    sources = [ROOT/'CMakeLists.txt', ROOT/'dependencies.json', ROOT/'scripts/prepare_dsp_ifcc.py']
    if (build/'generated/dsp_ifcc/ifcc_receipt.json').exists():
        sources.append(build/'generated/dsp_ifcc/ifcc_receipt.json')
    for directory in directories:
        sources.extend(p for p in (ROOT/directory).rglob('*')
                       if p.is_file() and p.suffix in ('.c', '.cpp', '.h', '.hlsl', '.cmake', '.inc'))
    patches = sorted((ROOT/'patches/xboxrecomp').glob('*.patch'))
    git_head = subprocess.check_output(['git', '-C', str(ROOT), 'rev-parse', 'HEAD'], text=True).strip()
    difference = subprocess.check_output(['git', '-C', str(ROOT), 'diff', 'HEAD'])
    receipt = dict(sha256=digest(exe), pdb_sha256=digest(exe.with_suffix('.pdb')),
                   recorded_utc=datetime.now(timezone.utc).isoformat(),
                   source_git_head=git_head, git_head=git_head,
                   git_diff_sha256=hashlib.sha256(difference).hexdigest(),
                   configuration='RelWithDebInfo', compile_options=options,
                   build_log=str(args.build_log), build_log_sha256=digest(args.build_log),
                   runtime_change=args.runtime_change, framework_patches=len(patches),
                   framework_patch_hashes={p.name:digest(p) for p in patches},
                   source_sha256={str(p.relative_to(ROOT)):digest(p) for p in sorted(set(sources))},
                   dependency_pins=json.loads((ROOT/'dependencies.json').read_text()))
    # The game module (PUNISHER_GAME_MODULE): the translated code, beside the runtime.
    module = exe.parent/'punisher_game.dll'
    cache = build/'CMakeCache.txt'
    module_build = cache.is_file() and 'PUNISHER_GAME_MODULE:BOOL=ON' in cache.read_text(errors='replace')
    if module.is_file():
        receipt['game_module'] = dict(file=module.name, sha256=digest(module),
                                      pdb_sha256=digest(module.with_suffix('.pdb')) if module.with_suffix('.pdb').is_file() else None)
    elif module_build:   # a runtime-only build (no disc): the first start compiles the module
        receipt['game_module'] = dict(file=module.name, sha256=None, pdb_sha256=None)
    exe.with_suffix('.exe.build.json').write_text(json.dumps(receipt, indent=2)+'\n')
    print(json.dumps({k:receipt.get(k) for k in ('sha256', 'pdb_sha256', 'source_git_head', 'framework_patches', 'game_module')}, indent=2))


if __name__ == '__main__':
    main()
