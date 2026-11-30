"""Receipt and evidence gates for the measured PFB service."""
import hashlib
import re


def pfb_service_capability(receipt, root):
    patches = list((root/'patches/xboxrecomp').glob('*-pfb-service.patch'))
    if not receipt or len(patches) != 1:
        return False
    digest = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
    if receipt.get('framework_patch_hashes', {}).get(patches[0].name) != digest(patches[0]):
        return False
    hashes = {k.replace('\\', '/'): v for k, v in receipt.get('source_sha256', {}).items()}
    return all((root/name).is_file() and hashes.get(name) == digest(root/name)
               for name in ['src/pfb_service/worker.h', 'src/pfb_service/service_gate.h',
                            'src/probe_audio_capture.c', 'src/renderer/frame_benchmark.h',
                            'src/probe_pfb_capture.inc','src/probe_pfb_capture.h','src/probe_graphics.c'])


def service_report(text):
    rows = re.findall(r'\[PFB SERVICE\] wakes=(\d+) clears=(\d+) expired=(\d+)', text)
    if len(rows) != 1:
        raise ValueError('Missing or duplicate joined PFB service report')
    wakes, clears, expired = map(int, rows[0])
    if clears <= 0 or clears + expired > wakes:
        raise ValueError('Invalid or inactive PFB service counters')
    return dict(wakes=wakes, clears=clears, expired=expired, scope='process lifetime including loading')
