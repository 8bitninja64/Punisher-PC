"""Bounded offline cadence comparison; no game/GPU completion claim."""
from pathlib import Path
import argparse,subprocess,json,hashlib
ROOT=Path(__file__).resolve().parents[1]
def main():
 ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--output',type=Path,required=True);args=ap.parse_args()
 if args.output.exists():raise ValueError('Refusing to overwrite evidence')
 rows=[];identities={}
 for count in (1,2047):
  for order in (('256','64','words'),('words','64','256')):
   for variant in order:
    exe=ROOT/'build/pfb_probe/RelWithDebInfo'/('pfb_walk_'+variant+'.exe')
    identities[variant]=hashlib.sha256(exe.read_bytes()).hexdigest()
    run=subprocess.run([str(exe),str(count)],capture_output=True,text=True,timeout=15)
    if run.returncode:raise RuntimeError(run.stderr+run.stdout)
    row=json.loads(run.stdout);row.update(variant=variant,order=list(order));rows.append(row)
 for count in (1,2047):
  group=[r for r in rows if r['packet_words']==count]
  assert len({r['digest'] for r in group})==1,'Delivered-word/GET trace changed'
  assert all(r['get']==r['put'] for r in group)
  assert all(r['stale_get_acks']==0 for r in group if r['variant']!='words')
  assert all(r['stale_get_acks']>0 for r in group if r['variant']=='words'),'Unsafe-boundary negative control failed'
 report=dict(rows=rows,executable_sha256=identities,scope='Synthetic service gaps in delivered words; wall time is not game performance. Parameter candidate fails GET boundary guard.')
 args.output.write_text(json.dumps(report,indent=2)+'\n');print(args.output)
if __name__=='__main__':main()
