"""Summarize the predeclared complete-cost gate without rerunning the probe."""
from pathlib import Path
import json, hashlib, sys
root=Path(__file__).resolve().parents[2]
out=Path(sys.argv[1])
log=(out/'run.log').read_text(encoding='utf-8-sig')
assert json.loads((out/'run_status.json').read_text())['exit_code']==0
assert 'qualification=pass draws=477 output_floats=5632032' in log
assert '100% tests passed' in (out/'ctest.log').read_text()
rows=[json.loads(line) for line in log.splitlines() if line.startswith('{')]
assert len(rows)==16
pairs=[]
for cold in range(2):
    for pair in range(4):
        a=next(v for v in rows if v['cold']==cold and v['pair']==pair and not v['candidate'])
        b=next(v for v in rows if v['cold']==cold and v['pair']==pair and v['candidate'])
        pairs.append(dict(cold=cold,pair=pair,reference_ms=a['total_ms']/a['passes'],candidate_ms=b['total_ms']/b['passes'],reduction_percent=100*(1-b['total_ms']/a['total_ms'])))
passed=all(p['reduction_percent']>0 for p in pairs if not p['cold'])
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
unfinished=json.loads((root/'private/test_evidence/clock_origin_01/final_report.json').read_text())['unfinished']
assert all(sha(root/k)==v for k,v in unfinished.items())
native=sha(root/'build/native/RelWithDebInfo/punisher_probe.exe')
assert native=='8a66bf5a438d8016bc56d1d434b40aad56383008cfc7c5e6f260b95e5a79d3e5'
report=dict(warm_gate_passed=passed,decision='Feasibility only; native integration not qualified' if passed else 'Reject integration: warm complete-cost gate failed; do not rerun unchanged candidate',pairs=pairs,measurements=rows,
    qualification='2/2 actual renderer alias/read-lease CTests; cold/warm GPU stream outputs, queued mutation, rejected early reset, detected stale-generation negative control',
    limits=['Historical477-draw stream-output sequence, not current gameplay or FPS','Warm repeats artificially reuse unchanged sources; cold includes reset and allocation','Exact input keys and actual page leases included; guest producer deduplication omitted','No pixel pipeline, actual renderer coalescing or guest completion boundaries','1MiB reference buffer explicitly selected; historical16MiB failure remains unresolved','Submission wall nested in total wall; thread CPU overlaps both; no GPU-duration measurement'],
    native_sha256=native,unfinished=unfinished,sources={str(p.relative_to(root)):sha(p) for p in Path(__file__).parent.glob('*') if p.is_file()},
    inputs={n:sha(root/'private/test_evidence/owned_input_gpu_01'/n) for n in ['workload.bin','programs.bin']},
    generated={n:sha(root/'build/gpu_lease_probe/generated'/n) for n in ['fixture.cpp','renderer.cpp','gpu_base.h','reference.h']})
(out/'report.json').write_text(json.dumps(report,indent=2))
print(json.dumps({'decision':report['decision'],'pairs':pairs},indent=2))
