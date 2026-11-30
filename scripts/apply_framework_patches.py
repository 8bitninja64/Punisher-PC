"""Apply the reviewed patch stack without overwriting unrecognized local edits."""
from pathlib import Path
import json
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SDK = ROOT / 'external/xboxrecomp'


def git(sdk, *args, check=True):
    return subprocess.run(['git', '-c', 'core.autocrlf=false', '-C', str(sdk), *args],
                          check=check, capture_output=True)


def normalized(path):
    return path.read_bytes().replace(b'\r\n', b'\n') if path.exists() else None


def apply_stack(sdk, patch_dir, expected):
    actual = git(sdk, 'rev-parse', 'HEAD').stdout.decode().strip()
    if actual != expected:
        raise ValueError('dependency revision differs from reviewed patch base')
    patches = sorted(patch_dir.glob('*.patch'))
    paths = set()
    for patch in patches:
        for name in re.findall(r'^(?:--- a/|\+\+\+ b/)(.+)$',
                               patch.read_text(encoding='utf-8'), re.M):
            rel = Path(name)
            if rel.is_absolute() or rel.drive or '..' in rel.parts:
                raise ValueError('unsafe patch path')
            paths.add(name)
    observed = {name: normalized(sdk / name) for name in paths}
    # Individual reverse checks fail when a later patch changes earlier hunk
    # context. Reconstruct each prefix in isolation and compare its file bytes.
    prefix = None
    with tempfile.TemporaryDirectory(prefix='punisher-patches-') as temporary:
        scratch = Path(temporary)
        git(scratch, 'init', '-q')
        for name in paths:
            original = git(sdk, 'show', 'HEAD:' + name, check=False)
            if original.returncode == 0:
                target = scratch / name
                target.parent.mkdir(parents=True, exist_ok=True)
                target.write_bytes(original.stdout)
        for index in range(len(patches) + 1):
            if all(normalized(scratch / name) == data for name, data in observed.items()):
                prefix = index
            if index < len(patches):
                git(scratch, 'apply', str(patches[index].resolve()))
    if prefix is None:
        raise ValueError('patched files do not match a reviewed stack prefix; local edits preserved')
    for index, patch in enumerate(patches):
        if index >= prefix:
            git(sdk, 'apply', '--ignore-space-change', '--check', str(patch.resolve()))
            git(sdk, 'apply', '--ignore-space-change', str(patch.resolve()))
        print(f"{patch.name}: {'already applied' if index < prefix else 'applied'}")


def main():
    expected = json.loads((ROOT / 'dependencies.json').read_text())['xboxrecomp']['commit']
    apply_stack(SDK, ROOT / 'patches/xboxrecomp', expected)


if __name__ == '__main__':
    main()
