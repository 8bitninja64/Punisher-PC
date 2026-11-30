"""Stage the pinned, already installed SDL2 and mapping database beside a build."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil

ROOT = Path(__file__).resolve().parents[1]

def stage(destination, dll):
    source = ROOT / 'third_party/controllers'
    pins = json.loads((source / 'provenance.json').read_text())
    digest = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
    if digest(dll) not in (pins['sdl']['dll_sha256'], pins['sdl']['official_windows']['dll_sha256']):
        raise ValueError('SDL2 DLL differs from reviewed dependency')
    if digest(source / 'gamecontrollerdb.txt') != pins['database']['sha256']:
        raise ValueError('Mapping database differs from reviewed dependency')
    destination.mkdir(parents=True, exist_ok=True)
    for item in (dll, source / 'gamecontrollerdb.txt', source / 'DB-LICENSE.txt', source / 'SDL-LICENSE.txt'):
        target = destination / item.name
        if target.exists() and digest(target) != digest(item):
            raise ValueError('Refusing to overwrite different controller dependency: ' + str(target))
        if not target.exists():
            shutil.copy2(item, target)
    (destination / 'controllers.json').write_text(json.dumps(pins, indent=2) + '\n')

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('destination', type=Path)
    parser.add_argument('--dll', type=Path, default=ROOT.parent / '_Tools/msys64/mingw64/bin/SDL2.dll')
    args = parser.parse_args()
    stage(args.destination.resolve(), args.dll.resolve())
