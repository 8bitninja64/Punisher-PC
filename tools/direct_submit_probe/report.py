"""Record direct-destination feasibility with explicit complete-cost limits."""
from pathlib import Path
import hashlib,json,sys
r=Path(__file__).resolve().parents[2];o=Path(sys.argv[1]).resolve()
assert o.is_relative_to(r/'private/test_evidence')
text=(o/'run.log').read_text();assert 'qualification=pass' in text and 'ERROR:' not in text
rows=[json.loads(line) for line in text.splitlines() if line.startswith('{')];assert len(rows)==16
pairs=[]
for cpu in [0,1]:
    for n in range(4):
        a=next(x for x in rows if x['cpu_only']==cpu and x['pair']==n and not x['direct'])
        b=next(x for x in rows if x['cpu_only']==cpu and x['pair']==n and x['direct'])
        assert a['passes']==b['passes'] and a['draws']==b['draws'] and a['bytes']==b['bytes']
        wall=100*(1-b['total_ms']/a['total_ms']);cycles=100*(1-b['cycles']/a['cycles'])
        pairs.append(dict(cpu_only=bool(cpu),pair=n,wall_reduction_percent=wall,cycle_reduction_percent=cycles,passes=(cycles>=5 if cpu else wall>0)))
passed=all(p['passes'] for p in pairs)
def sha(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
u=json.loads((r/'private/test_evidence/clock_origin_01/final_report.json').read_text())['unfinished'];assert all(sha(r/p)==h for p,h in u.items())
exe=r/'build/native/RelWithDebInfo/punisher_probe.exe';assert sha(exe)=='3cfd26d76aa18a9f055c70cd0cee5b4dd3601adba7baa294ce8ed86612de842b'
d=dict(passed=passed,decision='Advance only to actual-source reserve/commit prototype' if passed else 'Do not integrate: complete-wall gate not met; this does not prove decoding itself slower',pairs=pairs,measurements=rows,qualification=[l for l in text.splitlines() if l.startswith('qualification=')],native_sha256=sha(exe),unfinished=u,sources={p.relative_to(r).as_posix():sha(p) for p in Path(__file__).parent.iterdir() if p.is_file()},inputs={n:sha(r/'private/test_evidence/owned_input_gpu_01'/n) for n in ['workload.bin','programs.bin']},limitations=['Historical477-draw workload, not current native capture','Same batching in both modes; real pixel/resource/fence and reserve/commit ABI costs excluded','CPU-only cycles and wall are separate from GPU-inclusive wall; neither is measured GPU duration','1MiB reference, historical16MiB stream-output failure unresolved','No game FPS gain or whole-scene fidelity claim','Completion phase includes real GPU execution and host scheduling; these have not been separated','GetThreadTimes has coarse quantization, including zero short-window readings; do not infer zero CPU work'])
(o/'report.json').write_text(json.dumps(d,indent=2)+'\n');print(json.dumps(dict(decision=d['decision'],pairs=pairs),indent=2))
