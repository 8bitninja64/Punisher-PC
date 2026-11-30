"""Validate the locally built GP backend before selecting it."""
import json
from benchmark_checkpoint import digest


def gp_backend_settings(path):
    path=path.resolve(strict=True)
    receipt=json.loads(path.with_suffix('.dll.build.json').read_text())
    if (receipt.get('exit_code')!=0 or digest(path)!=receipt.get('dll_sha256')
            or receipt.get('donor_commit')!='aa54c34cae1c09410d74c69a44210a9867fe2d16'
            or receipt.get('archive_sha256')!='ff031c6daf89f4c2c78a5943920bf483b044e8ec805feaf1efe32c80f991b09c'):
        raise ValueError('GP DLL does not match its pinned build receipt')
    return dict(PUNISHER_GP_DSP='1',PUNISHER_GP_DLL=str(path))


def default_gp_backend(root):
    path = root / 'build/native/audio/punisher_gp_jit.dll'
    if not path.is_file() or not path.with_suffix('.dll.build.json').is_file():
        raise FileNotFoundError('Verified GP audio backend is not staged. Run python scripts/stage_gp_backend.py PATH_TO_VERIFIED_DLL, or explicitly select --gp-jit PATH, --gp-dsp, or --legacy-audio.')
    gp_backend_settings(path)
    return path
