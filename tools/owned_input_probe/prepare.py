"""Prepare reconstructed dominant-layout data and the actual public decoder."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT/'tools/input_footprint_probe'))
from analyze import records

parser = argparse.ArgumentParser()
parser.add_argument('capture', type=Path)
parser.add_argument('output', type=Path)
args = parser.parse_args()
output = args.output
output.mkdir(parents=True, exist_ok=True)
subprocess.run([sys.executable, str(ROOT/'tools/raw_fetch_probe/prepare.py'), str(output/'generated')], check=True)
capture = args.capture.read_bytes()
rows, _ = records(capture)
accepted = []
last = {}
distance = Counter()
for ordinal, row in enumerate(rows):
    eligible = row['mask'] == 7 and row['compact'] and not row['inline']
    eligible &= [row['attrs'][a][1:] for a in (0, 1, 2)] == [(20, 2, 3), (4, 0, 4), (20, 2, 2)]
    eligible &= row['attrs'][2][0] == row['attrs'][0][0]+12
    if not eligible:
        continue
    packets = bytearray()
    for slot, index in enumerate(row['vertex_indices']):
        value = row['inputs'][slot*48:(slot+1)*48]
        channels = struct.unpack_from('<4f', value, 16)
        quantized = [round(v*255) for v in channels]
        if any(not 0 <= v <= 255 for v in quantized):
            raise ValueError('Cannot reconstruct packed color')
        red, green, blue, alpha = quantized
        color = (alpha << 24) | (red << 16) | (green << 8) | blue
        # Raw values are reconstructed, not captured. The C fixture must verify
        # every decoded bit against the original captured outputs before timing.
        raw = value[:12]+struct.pack('<I', color)+value[32:40]
        position = (row['attrs'][0][0]+index*20) & 0x3ffffff
        color_address = (row['attrs'][1][0]+index*4) & 0x3ffffff
        key = (position, color_address)
        if key in last:
            distance[ordinal-last[key]] += 1
        last[key] = ordinal
        packets += struct.pack('<2I', *key)+raw
    accepted.append((row, packets))
with (output/'workload.bin').open('xb') as stream:
    stream.write(struct.pack('<2I', 0x31544149, len(accepted)))
    for row, packets in accepted:
        stream.write(struct.pack('<2I', row['vertices'], row['indices']))
        stream.write(packets)
        stream.write(struct.pack(f"<{row['indices']}I", *row['stream']))
        stream.write(row['inputs'])
report = dict(capture_sha256=hashlib.sha256(capture).hexdigest(), total_draws=len(rows),
              eligible_draws=len(accepted), vertices=sum(r['vertices'] for r,_ in accepted),
              unique_address_pairs=len(last), repeated_vertices=sum(distance.values()),
              repeat_distances=dict(distance),
              scope='Reconstructed 24-byte packets for dominant layout only; C decoder equivalence required. Noneligible draws excluded, not optimized.')
(output/'workload.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf-8')
print(json.dumps(report, indent=2))
