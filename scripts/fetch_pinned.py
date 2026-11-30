"""Download pinned, hash-checked open-source release files for the build.

Used by setup_from_iso.py, so a player needs no hand-prepared tools folder:
  - dsp56300 v0.1.3 (xemu's DSP JIT; GP audio) for Windows or Linux;
  - SDL2 2.32.10 for Windows (official release; controllers).
Files land in build/downloads and are reused while their SHA-256 matches.
A file whose hash differs is deleted and never used.

    python scripts/fetch_pinned.py NAME     (prints the local path)
"""
import hashlib
import sys
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOWNLOADS = ROOT / 'build/downloads'

# name: (url, sha256). Digests are the GitHub release asset digests.
PINS = {
    'dsp56300-windows': (
        'https://github.com/xemu-project/dsp56300/releases/download/v0.1.3/dsp56300-0.1.3-x86_64-pc-windows-gnu.tar.gz',
        'ff031c6daf89f4c2c78a5943920bf483b044e8ec805feaf1efe32c80f991b09c'),
    'dsp56300-linux': (
        'https://github.com/xemu-project/dsp56300/releases/download/v0.1.3/dsp56300-0.1.3-x86_64-unknown-linux-gnu.tar.gz',
        '04aff4e070913205a7913d8d8a6076f99150c347d21df584b76b436ed5170fc8'),
    'sdl2-windows': (
        'https://github.com/libsdl-org/SDL/releases/download/release-2.32.10/SDL2-2.32.10-win32-x64.zip',
        '6cf9706eefd0a4a06dc764007934d428afaf029fabdd408a9e646048c91e18fb'),
}
SDL2_OFFICIAL_DLL_SHA256 = 'b37740a72a7a9706216df9f0134894bb7a850b356fd149398c67d874cbcfacb4'


def sha256(path):
    h = hashlib.sha256()
    with open(path, 'rb') as f:
        for block in iter(lambda: f.read(1 << 20), b''):
            h.update(block)
    return h.hexdigest()


def fetch(name):
    url, expected = PINS[name]
    target = DOWNLOADS / url.rsplit('/', 1)[1]
    if target.exists() and sha256(target) == expected:
        return target
    DOWNLOADS.mkdir(parents=True, exist_ok=True)
    part = target.with_name(target.name + '.part')
    request = urllib.request.Request(url, headers={'User-Agent': 'recomp-setup'})
    with urllib.request.urlopen(request, timeout=120) as response, open(part, 'wb') as out:
        while block := response.read(1 << 20):
            out.write(block)
    got = sha256(part)
    if got != expected:
        part.unlink()
        raise SystemExit(f'{name}: downloaded file hash {got[:16]}... does not match the pin {expected[:16]}...')
    part.replace(target)
    return target


def sdl2_windows_dll():
    """The official SDL2.dll, unpacked from the pinned zip and hash-checked."""
    dll = DOWNLOADS / 'SDL2-2.32.10-win32-x64/SDL2.dll'
    if dll.exists() and sha256(dll) == SDL2_OFFICIAL_DLL_SHA256:
        return dll
    with zipfile.ZipFile(fetch('sdl2-windows')) as z:
        dll.parent.mkdir(parents=True, exist_ok=True)
        dll.write_bytes(z.read('SDL2.dll'))
    if sha256(dll) != SDL2_OFFICIAL_DLL_SHA256:
        dll.unlink()
        raise SystemExit('SDL2.dll in the pinned zip has an unexpected hash')
    return dll


if __name__ == '__main__':
    name = sys.argv[1] if len(sys.argv) > 1 else ''
    print(sdl2_windows_dll() if name == 'sdl2-windows-dll' else fetch(name))
