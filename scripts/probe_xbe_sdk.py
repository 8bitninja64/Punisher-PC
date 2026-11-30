"""Compare raw translation separately from unresolved XDK ABI hook inference.

The scanner's original configuration remains untouched. This probe deliberately
defines no API replacements: it tests translation, not runtime compatibility.
"""
from pathlib import Path
import subprocess
import tomllib
import json

ROOT = Path(__file__).resolve().parents[1]

def main():
    folder = ROOT / 'private/analysis/xbe_sdk'
    original = tomllib.loads((folder / 'game.toml').read_text())
    xbe = original['xbe']
    text = '[xbe]\n'
    values = dict(path='private/extracted/default.xbe', title=xbe['title'],
                  entry=xbe['entry'], out='private/generated/xbe_sdk_raw',
                  partitions=64, library='PunisherRaw.dll', code_sections=xbe['code_sections'])
    for key, value in values.items():
        text += f'{key} = {json.dumps(value)}\n'
    config = folder / 'translation_only.toml'
    config.write_text(text, encoding='utf-8')
    with (ROOT / 'private/test_evidence/sdk_recomp_raw.log').open('w') as log:
        subprocess.run([str(ROOT / 'build/sdk_clang/Release/xbe_recomp.exe'), str(config),
                        str(ROOT / 'private/extracted/default.xbe'),
                        str(ROOT / 'private/generated/xbe_sdk_raw')],
                       cwd=ROOT, stdout=log, stderr=subprocess.STDOUT, check=True)

if __name__ == '__main__':
    main()
