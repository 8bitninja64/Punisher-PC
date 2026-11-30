"""Run one ordered native pair; require clean admission and stop on failure."""
from pathlib import Path
import argparse,json,subprocess,sys
r=Path(__file__).resolve().parents[2]
p=argparse.ArgumentParser();p.add_argument('evidence',type=Path);p.add_argument('--pair',type=int,choices=[1,2],required=True);a=p.parse_args()
o=a.evidence.resolve();assert o.is_relative_to(r/'private/test_evidence')
if a.pair==2:
    previous=json.loads((o/'pair_01.json').read_text());assert previous['passes'] and not previous['scene_review_pending']
order=['control','candidate'] if a.pair==1 else ['candidate','control']
(o/f'pair_{a.pair:02d}_plan.json').open('x').write(json.dumps({'order':order,'frames':600,'gate':'Both mean and p95 improve in both orders, clean exit, unchanged save fixture and reviewed live scenes. Stop on first-pair failure. No concurrent builds or GPU fixtures.'},indent=2))
results={}
for mode in order:
    name=f'batch_decode_{mode}_{a.pair:02d}'
    cmd=[sys.executable,str(Path(__file__).with_name('run_native.py')),str(o),'--name',name,'--frames','600']
    if mode=='candidate':cmd.append('--enabled')
    subprocess.run(cmd,cwd=r,check=True,timeout=280)
    results[mode]=json.loads((o/(name+'_summary.json')).read_text())
    (o/f'pair_{a.pair:02d}_partial.json').write_text(json.dumps(results,indent=2))
reduction={key:100*(1-results['candidate']['metrics'][key]/results['control']['metrics'][key]) for key in ['mean_ms','p95_ms']}
report=dict(results=results,reduction_percent=reduction,passes=all(value>0 for value in reduction.values()),scene_review_pending=True)
(o/f'pair_{a.pair:02d}.json').write_text(json.dumps(report,indent=2));print(json.dumps(report,indent=2))
