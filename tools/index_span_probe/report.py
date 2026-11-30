from pathlib import Path
import hashlib,json,re,statistics,sys
r=Path(__file__).resolve().parents[2];o=Path(sys.argv[1]).resolve();assert o.is_relative_to(r/'private/test_evidence')
log=(o/'ctest.log').read_text();assert '100% tests passed out of 3' in log
cases=int(re.search(r'index_equivalence_cases=(\d+)',log)[1]);rows=[]
for match in re.finditer(r'index_timing,(\d+),(\d+),(\d+),(\d+),([\d.]+)',log):
 method,words,order,mode=map(int,match.groups()[:4]);rows.append(dict(method=method,words=words,order=order,candidate=bool(mode),ms=float(match[5])))
groups=[]
for method,n in sorted({(x['method'],x['words']) for x in rows}):
 selected=[x for x in rows if x['method']==method and x['words']==n];assert len(selected)==8
 reductions=[]
 for a,b in [(0,1),(3,2),(4,5),(7,6)]:
  control=next(x['ms'] for x in selected if x['order']==a);candidate=next(x['ms'] for x in selected if x['order']==b);reductions.append(100*(1-candidate/control))
 groups.append(dict(method=hex(method),words=n,control_median_ms=statistics.median(x['ms'] for x in selected if not x['candidate']),candidate_median_ms=statistics.median(x['ms'] for x in selected if x['candidate']),pair_reduction_percent=reductions))
def sha(p):
 with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
u=json.loads((r/'private/test_evidence/clock_origin_01/final_report.json').read_text())['unfinished'];assert all(sha(r/p)==h for p,h in u.items())
native=sha(r/'build/native/RelWithDebInfo/punisher_probe.exe');assert native=='3cfd26d76aa18a9f055c70cd0cee5b4dd3601adba7baa294ce8ed86612de842b'
d=dict(cases=cases,ctests=3,groups=groups,measurements=rows,native_sha256=native,unfinished=u,sources={p.relative_to(r).as_posix():sha(p) for p in Path(__file__).parent.iterdir() if p.is_file()},generated=json.loads((r/'build/index_span_probe/generated/index_receipt.json').read_text()),limits=['CPU wall of actual isolated walker/executor; no renderer or GPU work in timing','Unmatched native packet volume; no game FPS claim','Sub-millisecond timings and small guard costs are noisy; retain every order','Only non-incrementing index packets; all others remain scalar or prior register spans'])
(o/'report.json').write_text(json.dumps(d,indent=2));print(json.dumps(groups,indent=2))
