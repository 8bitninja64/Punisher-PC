"""Summarize bounded timestamp/poll evidence without conflating GPU and CPU time."""
from pathlib import Path
import hashlib,json,statistics,sys
r=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]).resolve();assert out.is_relative_to(r/'private/test_evidence')
log=(out/'run.log').read_text();assert 'timing_diagnostic=pass' in log and 'qualification=pass' in log and 'ERROR:' not in log
rows=[json.loads(x) for x in log.splitlines() if x.startswith('{')];assert len(rows)==32
for row in rows:
 assert row['draws']==31 and abs(row['wall_ms']-sum(row[k] for k in ['submit_ms','end_flush_ms','poll_ms']))<0.001
 assert row['gpu_draw_ms']<=row['gpu_envelope_ms']+0.00001
 assert row['query_ms']+row['yield_ms']<=row['poll_ms']+0.001
groups=[]
for pinned in [0,1]:
 for backoff in [0,1]:
  group=[x for x in rows if x['pinned']==pinned and x['backoff']==backoff];assert len(group)==8
  keys=['wall_ms','submit_ms','poll_ms','gpu_draw_ms','gpu_envelope_ms','query_ms','yield_ms','max_query_ms','max_yield_ms','polls']
  groups.append(dict(pinned=bool(pinned),backoff=bool(backoff),samples=len(group),median={k:statistics.median(x[k] for x in group) for k in keys},maximum={k:max(x[k] for x in group) for k in keys}))
def sha(p):
 with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
u=json.loads((r/'private/test_evidence/clock_origin_01/final_report.json').read_text())['unfinished'];assert all(sha(r/p)==h for p,h in u.items())
native=sha(r/'build/native/RelWithDebInfo/punisher_probe.exe');assert native=='3cfd26d76aa18a9f055c70cd0cee5b4dd3601adba7baa294ce8ed86612de842b'
history=json.loads((r/'private/test_evidence/fixed_epoch_profile_01/pfb_summary.json').read_text())
d=dict(groups=groups,measurements=rows,production_sha256=native,unfinished=u,fixture_sha256=sha(r/'build/direct_submit_probe/RelWithDebInfo/direct_submit_probe.exe'),sources={p.relative_to(r).as_posix():sha(p) for p in Path(__file__).parent.iterdir() if p.is_file()},historical_native=dict(executable='8a66bf5a438d8016bc56d1d434b40aad56383008cfc7c5e6f260b95e5a79d3e5',request_ack=history['paired_entry_to_ack_upper_bound'],last_false_ready=history['last_false_to_ready_observation']),decision='Keep polling backoff diagnostic-only; no matching native delay demonstrated. Direct vertex ABI remains unqualified.',limits=['GPU draw/envelope durations overlap CPU wall; never add them','Envelope excludes time before first GPU timestamp and is not CPU/GPU clock calibration','Long GetData CPU wall locates the stall, but does not identify a specific driver function or OS scheduling cause','Timestamp/readback instrumentation makes this diagnostic, not native performance or direct-decoding acceptance','Historical native PFB capture is8a66, not current3cfd; bounded active3cfd smoke is separate evidence'])
(out/'report.json').write_text(json.dumps(d,indent=2)+'\n');print(json.dumps(groups,indent=2))
