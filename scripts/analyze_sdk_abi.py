"""Prepare a private symbolized PE with the SDK's Ghidra converter, then export ABI evidence.

No ABI is inferred into the production configuration. Review callees and callers
before adopting a mapping. All converted game bytes and decompiler output stay private.
"""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tomllib

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--ghidra', type=Path, required=True)
    parser.add_argument('--name', default='ghidra_sdk_abi')
    args = parser.parse_args()
    if not args.name.replace('_', '').isalnum():
        raise ValueError('Invalid analysis name')
    folder = ROOT / 'private/analysis' / args.name
    folder.mkdir(exist_ok=False)
    source = ROOT / 'private/extracted/default.xbe'
    identity = hashlib.sha256(source.read_bytes()).hexdigest()
    review = json.loads((ROOT / 'config/xbe_sdk_abi_review.json').read_text())
    if identity != review['xbe_sha256']:
        raise ValueError('Unsupported executable')
    sdk = ROOT / 'external/XboxXBERecomp'
    pin = subprocess.check_output(['git', '-C', str(sdk), 'rev-parse', 'HEAD'], text=True).strip()
    if pin != review['sdk_revision']:
        raise ValueError('SDK revision differs from reviewed converter')
    original = ROOT / 'private/analysis/xbe_sdk/game.toml'
    config = tomllib.loads(original.read_text())
    # The SDK converter accepts absolute paths and reads only these metadata tables.
    pe_config = folder / 'game.toml'
    text = '[xbe]\npath = ' + json.dumps(source.as_posix()) + '\n'
    text += 'out = ' + json.dumps((ROOT / 'private/generated/xbe_sdk_raw').as_posix()) + '\n'
    for table in ('functions', 'symbols'):
        text += '\n[' + table + ']\n'
        for key, value in config[table].items():
            text += json.dumps(key) + ' = ' + json.dumps(value) + '\n'
    pe_config.write_text(text)
    image = folder / 'analysis.exe'
    subprocess.run([sys.executable, str(sdk / 'tools/symbols/xbe2pe.py'), str(pe_config), str(image)], check=True)
    seeds = folder / 'seeds.csv'
    pending = [name for name, locations in config['abi'].items() if '?' in locations]
    seeds.write_text(''.join(f'{name},{config["symbols"][name]:08X}\n' for name in pending))
    command = [str(args.ghidra.resolve() / 'support/analyzeHeadless.bat'), str(folder), 'PunisherAbi',
               '-import', str(image), '-noanalysis', '-max-cpu', '1',
               '-scriptPath', str(ROOT / 'tools/ghidra'), '-postScript', 'ExportAbiEvidence.java',
               str(seeds), str(folder / 'evidence')]
    with (folder / 'ghidra.log').open('w') as log:
        result = subprocess.run(command, stdout=log, stderr=subprocess.STDOUT)
    missing = [name for name in pending if not (folder / 'evidence' / (name + '.txt')).is_file()]
    (folder / 'receipt.json').write_text(json.dumps(dict(xbe_sha256=identity, sdk_revision=pin,
        image_sha256=hashlib.sha256(image.read_bytes()).hexdigest(), command=command,
        exit_code=result.returncode, missing=missing,
        exports=len(list((folder / 'evidence').glob('*.txt')))), indent=2) + '\n')
    if result.returncode or missing:
        raise RuntimeError(f'Ghidra failed; see {folder / "ghidra.log"}')
    print(folder / 'receipt.json')


if __name__ == '__main__':
    main()
