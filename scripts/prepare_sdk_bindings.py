"""Create a private reviewed SDK configuration; never alter scanner output."""
import hashlib
import argparse
import json
from pathlib import Path
import subprocess
import tomllib

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--generate', action='store_true', help='Run the patched recompiler after preparing the overlay')
    args = parser.parse_args()
    review = json.loads((ROOT / 'config/xbe_sdk_abi_review.json').read_text())
    sdk = ROOT / 'external/XboxXBERecomp'
    xbe = ROOT / 'private/extracted/default.xbe'
    if hashlib.sha256(xbe.read_bytes()).hexdigest() != review['xbe_sha256']:
        raise ValueError('Executable differs from reviewed image')
    pin = subprocess.check_output(['git', '-C', str(sdk), 'rev-parse', 'HEAD'], text=True).strip()
    if pin != review['sdk_revision']:
        raise ValueError('SDK differs from reviewed revision')
    config = tomllib.loads((ROOT / 'private/analysis/xbe_sdk/game.toml').read_text())
    for old, correction in review['symbol_corrections'].items():
        address = int(correction['address'], 0)
        if config['symbols'][old] != address or config['symbols'][correction['replacement']] not in (0, address):
            raise ValueError('Symbol correction no longer applies')
        config['symbols'][old] = 0
        config['symbols'][correction['replacement']] = address
        del config['abi'][old]
    for mapping in review['mappings']:
        if config['symbols'][mapping['name']] != int(mapping['address'], 0):
            raise ValueError('Mapping address differs')
        config['abi'][mapping['name']] = mapping['arguments']
    if any('?' in locations for locations in config['abi'].values()):
        raise ValueError('Unreviewed argument map remains')
    for name, binding in review.get('additional_symbols', {}).items():
        address = int(binding['address'], 0)
        if config['symbols'].get(name, 0) not in (0, address):
            raise ValueError('Additional symbol conflicts with scanner')
        config['symbols'][name] = address
    for name, binding in review['data'].items():
        config['data'][name] = int(binding['address'], 0)
    config['xbe']['path'] = xbe.as_posix()
    config['xbe']['out'] = (ROOT / 'private/generated/xbe_sdk_reviewed').as_posix()
    config['xbe']['library'] = 'PunisherSdkProbe.dll'
    # Keep upstream 5849 layout selection, but do not call that title-specific validation.
    output = ROOT / 'private/analysis/xbe_sdk/reviewed.toml'
    output.write_text('\n'.join('[' + table + ']\n' + '\n'.join(
        json.dumps(key) + ' = ' + json.dumps(value) for key, value in values.items())
        for table, values in config.items()) + '\n', encoding='utf-8')
    print(output)
    if args.generate:
        command = [str(ROOT / 'build/sdk_clang/Release/xbe_recomp.exe'), str(output), str(xbe),
                   config['xbe']['out'], '--xdk', str(sdk / 'xdk')]
        log = ROOT / 'private/test_evidence/sdk_reviewed_codegen.log'
        with log.open('w') as stream:
            subprocess.run(command, cwd=ROOT, stdout=stream, stderr=subprocess.STDOUT, check=True)


if __name__ == '__main__':
    main()
