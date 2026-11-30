"""Run one bounded raw-fetch experiment, preserving sources and both run orders."""
import hashlib,json,subprocess,sys
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def main():
 import argparse,shutil,statistics
 ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--name',required=True);a=ap.parse_args()
 if not a.name.replace('_','').isalnum():raise ValueError('Invalid evidence name')
 out=ROOT/'private/test_evidence'/a.name;out.mkdir(exist_ok=False)
 exe=ROOT/'build/raw_fetch_probe/RelWithDebInfo/raw_fetch_probe.exe'
 sources=list((ROOT/'tools/raw_fetch_probe').glob('*'))+[Path(__file__).resolve()]
 sources=[p for p in sources if p.is_file()]
 for p in sources:
  dest=out/'sources'/p.relative_to(ROOT);dest.parent.mkdir(parents=True,exist_ok=True);shutil.copy2(p,dest)
 for p in (ROOT/'build/raw_fetch_probe/generated').iterdir():
  if p.is_file():dest=out/'generated'/p.name;dest.parent.mkdir(exist_ok=True);shutil.copy2(p,dest)
 shutil.copy2(exe,out/exe.name);shutil.copy2(exe.with_suffix('.pdb'),out/exe.with_suffix('.pdb').name)
 manifest={'binary_sha256':sha(exe),'sources':{str(p.relative_to(ROOT)):sha(p) for p in sources},'scope':'Synthetic float3/D3DCOLOR/float2 input; actual extracted CPU decoder versus GPU raw loads. Includes owned copies, upload, draw and real completion. No production integration or game FPS claim.'}
 (out/'manifest.json').write_text(json.dumps(manifest,indent=2))
 with (out/'stdout.log').open('w') as stdout,(out/'stderr.log').open('w') as stderr:
  result=subprocess.run([str(exe)],stdout=stdout,stderr=stderr,cwd=ROOT,timeout=120)
 rows=[json.loads(line) for line in (out/'stdout.log').read_text().splitlines() if line.startswith('{')]
 summary={}
 for n in sorted({r['vertices'] for r in rows}):
  modes={m:[r['total_ms'] for r in rows if r['vertices']==n and r['raw']==m] for m in (0,1)}
  summary[n]={'cpu_median_ms':statistics.median(modes[0]),'raw_median_ms':statistics.median(modes[1]),'paired_cpu_over_raw':[modes[0][i]/modes[1][i] for i in range(len(modes[0]))]}
 passed=result.returncode==0 and len(rows)==24 and 'queued_resource_mutation=pass visible_output=pass' in (out/'stdout.log').read_text() and 'qualification pairs=64 borrowed_mutation=pass stale_negative=detected bounds=3' in (out/'stdout.log').read_text()
 (out/'report.json').write_text(json.dumps({'passed':passed,'exit_code':result.returncode,'rows':rows,'summary':summary,'scope':manifest['scope']},indent=2))
 print(json.dumps({'passed':passed,'summary':summary},indent=2));return 0 if passed else 1
if __name__=='__main__':raise SystemExit(main())
