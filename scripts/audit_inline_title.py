"""Summarize a read-only Ghidra inline-header audit and retained command fixture."""
import argparse,hashlib,json
from pathlib import Path

if __name__=='__main__':
 p=argparse.ArgumentParser(description=__doc__)
 p.add_argument('--ghidra',type=Path,required=True)
 p.add_argument('--recorded',type=Path,required=True)
 p.add_argument('--output',type=Path,required=True)
 a=p.parse_args()
 g=json.loads(a.ghidra.read_text());r=json.loads(a.recorded.read_text())
 result=dict(instructions_scanned=g['instructions_scanned'],immediate_candidates=len(g['candidates']),
             recorded_draws=len(r['draws']),recorded_inline_words=sum(d['inline_words'] for d in r['draws']),
             input_sha256={str(x):hashlib.sha256(x.read_bytes()).hexdigest() for x in (a.ghidra,a.recorded)},
             scope='Static low-bit matches are candidates, not command construction. This retained fixture does not cover the campaign. Absence here does not prove absence of computed headers or other inline draws.')
 with a.output.open('x') as f:json.dump(result,f,indent=2)
 print(json.dumps(result,indent=2))
