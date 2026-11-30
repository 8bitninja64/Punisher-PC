"""Reproducible, read-only audit of the pinned alternative graphics runtime."""
from pathlib import Path
import argparse
import hashlib
import json
import re
import subprocess
import tomllib

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--reviewed', action='store_true', help='Audit the reviewed overlay instead of scanner output')
    args = parser.parse_args()
    sdk = ROOT/'external/XboxXBERecomp'
    config_path = ROOT/'private/analysis/xbe_sdk'/('reviewed.toml' if args.reviewed else 'game.toml')
    config = tomllib.loads(config_path.read_text())
    source_path = sdk/'runtime/xdk/d3d8.cpp'
    source = source_path.read_text()
    device = source.split('HLE_STDCALL(Direct3D_CreateDevice, 6)', 1)[1].split('std::lock_guard', 1)[0]
    required = sorted(set(re.findall(r'XDK_DATA\((\w+)\)', device)))
    needles = ['RunPushBuffer fixups are not applied',
               'pushed commands draw from vertex arrays',
               'anything but a method header']
    findings = {needle: [{'line': i, 'text': line.strip()}
                         for i, line in enumerate(source.splitlines(), 1) if needle in line]
                for needle in needles}
    result = dict(
        sdk_commit=subprocess.check_output(['git','-C',str(sdk),'rev-parse','HEAD'],text=True).strip(),
        config_sha256=hashlib.sha256(config_path.read_bytes()).hexdigest(),
        source_sha256=hashlib.sha256(source_path.read_bytes()).hexdigest(),
        missing_symbols=[k for k,v in config['symbols'].items() if not v],
        missing_data=[k for k,v in config['data'].items() if not v],
        unresolved_abi={k:v for k,v in config['abi'].items() if '?' in v},
        create_device_required_data=required,
        create_device_missing_data=[k for k in required if not config['data'].get(k)],
        default_state_bound=bool(config['symbols'].get('D3D_InitDefaultState')),
        fvf_shader_bound=bool(config['data'].get('D3D_FvfShader')),
        source_findings=findings,
        verdict='Full migration requires execution validation and pushbuffer integration; resolved maps/data alone are not a working renderer.',
        limitations='Static source/configuration audit only; no alternative-runtime Punisher boot or shader equivalence claimed.')
    out=ROOT/'private/analysis/xbe_sdk'/('graphics_audit_reviewed.json' if args.reviewed else 'graphics_audit.json')
    out.write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(result,indent=2))


if __name__=='__main__':
    main()
