"""Retain the offline indexed-constant gate and its explicit scope limits."""
from pathlib import Path
import hashlib,json,sys
root=Path(__file__).resolve().parents[2];out=Path(sys.argv[1])
log=(out/'run.log').read_text(encoding='utf-8-sig')
assert json.loads((out/'run_status.json').read_text())['exit_code']==0
for n in (4,16):assert f'qualification=pass limit={n} output_floats=5632032 borrowed_constants=pass wrong_state=detected' in log
rows=[json.loads(s) for s in log.splitlines() if s.startswith('{')];assert len(rows)==16
pairs=[]
for n in (4,16):
    for order in range(4):
        a=next(v for v in rows if v['limit']==n and v['pair']==order and not v['candidate'])
        b=next(v for v in rows if v['limit']==n and v['pair']==order and v['candidate'])
        pairs.append(dict(limit=n,pair=order,reference_ms=a['total_ms']/a['passes'],candidate_ms=b['total_ms']/b['passes'],reduction_percent=100*(1-b['total_ms']/a['total_ms']),candidate_draws_per_sequence=b['candidate_draws']/b['passes']))
passed=all(p['reduction_percent']>0 for p in pairs if p['limit']==4)
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
unfinished=json.loads((root/'private/test_evidence/clock_origin_01/final_report.json').read_text())['unfinished'];assert all(sha(root/k)==v for k,v in unfinished.items())
native=sha(root/'build/native/RelWithDebInfo/punisher_probe.exe');assert native=='8a66bf5a438d8016bc56d1d434b40aad56383008cfc7c5e6f260b95e5a79d3e5'
capture=root/'private/test_evidence/fixed_append_live_01';manifest=json.loads((capture/'report.json').read_text())
result=dict(feasibility_gate_passed=passed,decision='Advance to isolated actual-renderer ownership/boundary fixture; no native integration' if passed else 'Reject',pairs=pairs,measurements=rows,
    qualification='Two batch limits, unchanged5,632,032-component GPU tolerance, borrowed constant mutation and wrong-index negative controls; timed outputs checked after every pair member',
    limits=['Synthetic grouping omits real pixel/resource/completion boundaries and native existing coalescing','Decode, copied ownership, uploads, draws and completion are included','Thread CPU overlaps wall; no measured GPU duration','Historical1MiB reference selected; old16MiB failure unresolved','RenderDoc matching resources do not prove unchanged contents; selected4-draw opportunity only','No native FPS or full visual equivalence claim'],
    capture_executable=manifest['executable_sha256'],capture_sha256=sha(capture/'frame_capture.rdc'),
    native_sha256=native,unfinished=unfinished,
    sources={str(p.relative_to(root)):sha(p) for p in Path(__file__).parent.glob('*') if p.is_file()},
    generated={n:sha(root/'build/program_batch_probe/generated'/n) for n in ['gpu_base.h','reference.h']},
    inputs={n:sha(root/'private/test_evidence/owned_input_gpu_01'/n) for n in ['workload.bin','programs.bin']},
    next='Copied-renderer indexed constants only for qualified input layout/programs; full per-draw validation, immutable state/input ownership and all alias/texture/target/geometry/program/flush/fence/readback boundaries. Require pixel/ownership/mutation/negative controls before isolated native trial.')
(out/'report.json').write_text(json.dumps(result,indent=2));print(json.dumps({'decision':result['decision'],'pairs':pairs},indent=2))
