"""Run exact-exit negative and positive clock controls; retain all output."""
from pathlib import Path
import argparse,subprocess,json,hashlib
p=argparse.ArgumentParser(description=__doc__);p.add_argument('binaries',type=Path);p.add_argument('output',type=Path);a=p.parse_args();a.output.mkdir(exist_ok=False)
results=[]
for name,expected in [('baseline',1),('candidate',0),('baseline_real',0),('candidate_real',0)]:
 exe=a.binaries/(name+'.exe');run=subprocess.run([str(exe.resolve())],capture_output=True,text=True,timeout=10)
 (a.output/(name+'.log')).write_text(run.stdout+run.stderr)
 okay=run.returncode==expected
 if name=='baseline':okay=okay and 'second_returned_during_initialization=1' in run.stdout and 'second=733333333000000 after=0' in run.stdout
 if name=='candidate':okay=okay and 'second_returned_during_initialization=0' in run.stdout and 'first=0 second=0 after=0' in run.stdout
 if name.endswith('_real'):okay=okay and run.stdout.count('pass=1')==4
 results.append(dict(name=name,exit_code=run.returncode,expected_exit=expected,passed=okay,sha256=hashlib.sha256(exe.read_bytes()).hexdigest()))
(a.output/'report.json').write_text(json.dumps(results,indent=2)+'\n');print(json.dumps(results,indent=2));raise SystemExit(0 if all(r['passed'] for r in results) else 1)
