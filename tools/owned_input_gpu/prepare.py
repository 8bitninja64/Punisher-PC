"""Prepare captured shader/constants sidecar; all title data stays private."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/input_footprint_probe'))
from analyze import records
p=argparse.ArgumentParser();p.add_argument('capture',type=Path);p.add_argument('output',type=Path);args=p.parse_args()
subprocess.run([sys.executable,str(ROOT/'tools/owned_input_probe/prepare.py'),str(args.capture),str(args.output)],check=True)
data=args.capture.read_bytes();rows,_=records(data);selected=[]
for row in rows:
    if (row['mask']==7 and row['compact'] and not row['inline']
        and [row['attrs'][a][1:] for a in (0,1,2)]==[(20,2,3),(4,0,4),(20,2,2)]
        and row['attrs'][2][0]==row['attrs'][0][0]+12):selected.append(row)
with (args.output/'programs.bin').open('xb') as f:
    f.write(struct.pack('<2I',0x31504749,len(selected)))
    for row in selected:
        f.write(struct.pack('<3I',row['vertices'],row['indices'],len(row['program'])//16))
        f.write(row['program']);f.write(row['constants'])
(args.output/'gpu_prepare.json').write_text(json.dumps(dict(capture_sha256=hashlib.sha256(data).hexdigest(),draws=len(selected),scope='Captured programs and constants for dominant-layout callbacks; no textures, surfaces or barriers'),indent=2))
