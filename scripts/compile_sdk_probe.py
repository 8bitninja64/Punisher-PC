"""Compile all raw XboxXBERecomp partitions to objects, without claiming a port."""
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor
import json
import subprocess

ROOT = Path(__file__).resolve().parents[1]
CLANG = Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/x64/bin/clang++.exe')
SDK = ROOT / 'external/XboxXBERecomp'
GEN = ROOT / 'private/generated/xbe_sdk_raw'
OUT = ROOT / 'build/sdk_objects'

def compile_one(source):
    command = [str(CLANG), '-std=c++20', '-c', '-O0', '-w', '-nostdinc', '-nostdinc++',
               '-fms-compatibility-version=19.40', '-DX86_GAME_CODE',
               '-I', str(SDK / 'runtime'), '-I', str(SDK / 'runtime/cpu/freestanding'),
               '-I', str(GEN), str(source), '-o', str(OUT / (source.stem + '.obj'))]
    result = subprocess.run(command, capture_output=True, text=True)
    (OUT / (source.stem + '.log')).write_text(result.stdout + result.stderr, encoding='utf-8')
    return dict(file=source.name, exit_code=result.returncode)

def main():
    OUT.mkdir(parents=True, exist_ok=True)
    sources = sorted(GEN.glob('x86_recomp.*.cpp'))
    if not sources:
        raise ValueError('no generated partitions')
    with ThreadPoolExecutor(max_workers=2) as pool:
        results = list(pool.map(compile_one, sources))
    (ROOT / 'private/test_evidence/sdk_object_compile.json').write_text(json.dumps(results, indent=2))
    failures = sum(r['exit_code'] != 0 for r in results)
    print(f'{len(results)} translation units attempted, {failures} failed; not linked or executed')
    raise SystemExit(bool(failures))

if __name__ == '__main__':
    main()
