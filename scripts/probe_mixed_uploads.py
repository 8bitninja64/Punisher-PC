"""Test whether synthetic mixed submissions reproduce the retained Map tail."""
from pathlib import Path
import argparse,json,subprocess,os,hashlib,re,time
ROOT=Path(__file__).resolve().parents[1]
def main():
 ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--sequence',type=Path,required=True);ap.add_argument('--name',required=True);a=ap.parse_args()
 if not re.fullmatch('[a-zA-Z0-9_]+',a.name):raise ValueError('unsafe name')
 s=json.loads(a.sequence.read_text());assert s['complete'];ops=s['operations']
 out=ROOT/'private/test_evidence'/a.name;out.mkdir(exist_ok=False)
 paths={}
 for mode in ['small','large']:
  lines=[]
  for o in ops:
   if o['kind']=='map':continue
   kind={'ordinary':'O','resident':'R','completion':'C','flush':'F'}[o['kind']]
   count=o.get('count',0);vertices=(3 if mode=='small' else min(count,65536)) if kind=='R' else o.get('vertices',0)
   lines.append(f"{kind} {count} {vertices} {o.get('stride',0)}\n")
  paths[mode]=out/(mode+'.txt');paths[mode].write_text(''.join(lines))
 exe=ROOT/'build/mixed_upload_probe/RelWithDebInfo/mixed_upload_probe.exe'
 inputs=[ROOT/'build/mixed_upload_probe/generated/fixture.cpp',ROOT/'build/mixed_upload_probe/generated/renderer.cpp',ROOT/'tools/mixed_upload_probe/workload.h']
 if any(p.stat().st_mtime_ns>exe.stat().st_mtime_ns for p in inputs):raise RuntimeError('Stale probe: rebuild successfully before running')
 report={'executable_sha256':hashlib.sha256(exe.read_bytes()).hexdigest(),'sequence_sha256':hashlib.sha256(a.sequence.read_bytes()).hexdigest(),'scope':'Synthetic pixels/shader, EVENT completion and final readback; captured order/count/stride, assumed resident input counts. Not a game speedup.','gate':'Both orders and both input assumptions: ordinary mean Map >=20us, p95 >=100us, total > resident Map total. No candidate tested.','runs':[]}
 (out/'report.json').write_text(json.dumps(report,indent=2))
 env={k:v for k,v in os.environ.items() if not k.startswith(('RECOMP_','PUNISHER_'))}
 for n,mode in enumerate(['small','large','large','small']):
  start=time.perf_counter()
  try:r=subprocess.run([str(exe),'--mixed',str(paths[mode])],env=env,capture_output=True,timeout=30);code=r.returncode;stdout=r.stdout;stderr=r.stderr
  except subprocess.TimeoutExpired as e:code='timeout';stdout=e.stdout or b'';stderr=e.stderr or b''
  (out/f'{n}_{mode}.log').write_bytes(stdout+stderr)
  maps=[dict(kind=int(k),count=int(c),bytes=int(b),sum_us=float(t),p95_us=float(p),max_us=float(m)) for k,c,b,t,p,m in re.findall(rb'MAP kind=(\d+) count=(\d+) bytes=(\d+) sum_us=([\d.]+) p95_us=([\d.]+) max_us=([\d.]+)',stdout)]
  summary=re.search(rb'MIXED frames=(\d+) wall_ms=([\d.]+) visible=(\d+) digest=([0-9a-f]+)',stdout)
  row={'mode':mode,'exit':code,'elapsed_s':time.perf_counter()-start,'maps':maps,'summary':summary.group(0).decode() if summary else None}
  if code==0 and len(maps)==3 and summary:
   ordinary,resident=maps[:2];row['reproduced']=ordinary['sum_us']/ordinary['count']>=20 and ordinary['p95_us']>=100 and ordinary['sum_us']>resident['sum_us']
  else:row['reproduced']=False
  report['runs'].append(row);(out/'report.json').write_text(json.dumps(report,indent=2));print(row,flush=True)
  if code!=0:break
 report['reproduced']=len(report['runs'])==4 and all(r['reproduced'] for r in report['runs'])
 (out/'report.json').write_text(json.dumps(report,indent=2));print('reproduced=',report['reproduced'])
 return 0 if len(report['runs'])==4 and all(r['exit']==0 for r in report['runs']) else 1
if __name__=='__main__':raise SystemExit(main())
