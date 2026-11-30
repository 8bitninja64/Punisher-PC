"""Generate an isolated original fixup body using supported SDK analysis ranges.

This is an offline translation probe, not a replacement production configuration.
It neither extracts nor edits generated source bodies.
"""
import hashlib
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]


def main():
    review = json.loads((ROOT / 'config/xbe_sdk_abi_review.json').read_text())
    xbe = ROOT / 'private/extracted/default.xbe'
    sdk = ROOT / 'external/XboxXBERecomp'
    if hashlib.sha256(xbe.read_bytes()).hexdigest() != review['xbe_sha256']:
        raise ValueError('Unreviewed executable')
    if subprocess.check_output(['git', '-C', str(sdk), 'rev-parse', 'HEAD'], text=True).strip() != review['sdk_revision']:
        raise ValueError('Unreviewed SDK')
    folder = ROOT / 'private/analysis/xbe_sdk_fixup'
    folder.mkdir(exist_ok=True)
    output = ROOT / 'private/generated/xbe_sdk_fixup'
    config = folder / 'probe.toml'
    config.write_text('[xbe]\npath = ' + json.dumps(xbe.as_posix()) + '\nout = ' + json.dumps(output.as_posix()) + '''
partitions = 1
library = "FixupProbe.dll"
code_sections = ["D3D"]
# Analysis-only exclusion of everything except this reviewed function.
data_ranges = [[0, 0x321950], [0x3219E1, 0xFFFFFFFF]]
[[function]]
at = 0x321950
end = 0x3219E1
''')
    with (ROOT / 'private/test_evidence/sdk_fixup_codegen.log').open('w') as log:
        subprocess.run([str(ROOT / 'build/sdk_clang/Release/xbe_recomp.exe'), str(config),
                        str(xbe), str(output)], cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)
    print(output)


if __name__ == '__main__':
    main()
