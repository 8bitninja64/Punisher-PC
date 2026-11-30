"""Exercise ownership, bounded completion, non-overwrite and malformed input."""
import argparse
import hashlib
from pathlib import Path
import struct
import subprocess
import tempfile
from analyze import analyze, records

parser = argparse.ArgumentParser()
parser.add_argument('executable', type=Path)
args = parser.parse_args()
exe = args.executable.resolve(strict=True)
with tempfile.TemporaryDirectory() as temp:
    root = Path(temp)
    trigger, capture = root/'trigger', root/'capture.bin'
    missing = subprocess.run([str(exe), str(capture), str(trigger)], capture_output=True)
    assert missing.returncode == 3 and not capture.exists()
    trigger.touch()
    subprocess.run([str(exe), str(capture), str(trigger)], check=True)
    data = capture.read_bytes()
    rows, reason = records(data)
    assert len(rows) == 512 and reason == 1
    assert all(struct.unpack_from('<f', row['inputs'])[0] == 1+i for i, row in enumerate(rows))
    result = analyze(data)
    assert result['cross_draw_matching_observations'] == 511
    assert result['cross_draw_changed_observations'] == 511
    assert result['distinct_address_format_keys'] == 2
    original = hashlib.sha256(data).hexdigest()
    repeated = subprocess.run([str(exe), str(capture), str(trigger)], capture_output=True)
    assert repeated.returncode == 94 and hashlib.sha256(capture.read_bytes()).hexdigest() == original
    bad = bytearray(data)
    struct.pack_into('<I', bad, 20+40+256+3*4, 2)  # Out-of-range dedup slot.
    for broken in (data[:-1], data+b'X', bytes(20), bytes(bad)):
        try:
            records(broken)
        except ValueError:
            pass
        else:
            raise AssertionError('Malformed trace accepted')
    bounded = root/'capacity.bin'
    subprocess.run([str(exe), str(bounded), str(trigger), 'capacity'], check=True)
    limited, reason = records(bounded.read_bytes())
    assert reason == 2 and 0 < len(limited) < 512 and bounded.stat().st_size <= 16*1024*1024
print('PASS: missing trigger, 512-record limit, ownership/mutation, non-overwrite, four malformed controls, byte cap')
