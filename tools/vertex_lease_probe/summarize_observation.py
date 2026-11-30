"""Validate and summarize the bounded diagnostic; never report its FPS as gain."""
from pathlib import Path
import hashlib,json,sys
root=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]).resolve()
observation=json.loads((out/'observation.json').read_text());run=json.loads((out/'report.json').read_text())
assert observation['schema']==1 and observation['frames']==32 and len(observation['rows'])==32
keys=('callbacks','eligible','guard_failed','key_miss','changed','same_frame','cross_frame')
for frame,row in enumerate(observation['rows']):
    assert row['frame']==frame and all(isinstance(row[k],int) and row[k]>=0 for k in keys)
    assert row['eligible']<=row['callbacks'] and row['eligible']==sum(row[k] for k in keys[2:])
assert run['exit_code']==0 and run['fixture_unchanged'] and run['measurement_complete'] and not run['fault_lines']
totals={k:sum(r[k] for r in observation['rows']) for k in keys}
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
protected=json.loads((root/'private/test_evidence/clock_origin_01/final_report.json').read_text())['unfinished']
assert all(sha(root/p)==v for p,v in protected.items())
normal=sha(root/'build/native/RelWithDebInfo/punisher_probe.exe')
assert normal=='a4f463639dd06a72aa3102f5bc8b5daff36018569efc415e643b5179c764beff'
summary=dict(totals=totals,cross_frame_percent=100*totals['cross_frame']/totals['eligible'],
    stable_total_percent=100*(totals['same_frame']+totals['cross_frame'])/totals['eligible'],owned_bytes=observation['owned_bytes'],
    scope='Diagnostic after accepted resident callbacks in one quiet checkpoint window. 32 flip-index buckets; first can be partial. Added guards can affect scheduling. No decode bypass; no native speedup measurement or sustained gameplay acceptance.',
    conclusion='Live unchanged-generation reuse is frequent enough to justify an isolated native cache candidate with exact-output verification, followed by matched timing. Do not integrate from this observation alone.',
    diagnostic_executable_sha256=run['executable_sha256'],normal_executable_sha256=normal,unfinished_preserved=True,
    observation_sha256=sha(out/'observation.json'),run_report_sha256=sha(out/'report.json'),scene=run['measurement_scene_capture'])
(out/'observation_summary.json').write_text(json.dumps(summary,indent=2)+'\n');print(json.dumps(summary,indent=2))
