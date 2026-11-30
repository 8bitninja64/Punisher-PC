"""Retain ownership-inclusive fixture evidence without making a native FPS claim."""
from pathlib import Path
import hashlib,json,re,shutil
root=Path(__file__).resolve().parents[2];out=root/'private/test_evidence/owned_fixed_groups_01'
if (out/'report.json').exists():raise SystemExit('Historical report already exists; do not relabel its timings with a later binary.')
log=(out/'final.log').read_text();rows=[json.loads(line) for line in log.splitlines() if line.startswith('{')]
assert len(rows)==24 and len({r['digest'] for r in rows})==1
assert 'owned contract source mutation and textured fallback: pass' in log
assert 'owned state variant=5 builds=4 hits=1122 groups=4' in log
assert all('different=0' in line for line in log.splitlines() if line.startswith('strip qualification'))
pairs=[]
for round in range(4):
 d={r['variant']:r for r in rows if r['round']==round};assert set(d)==set(range(6))
 pairs.append(dict(round=round,cpu_ms=d[0]['total_ms'],owned_ms=d[4]['total_ms'],owned_shared_state_ms=d[5]['total_ms'],
                   shared_reduction_percent=100*(1-d[5]['total_ms']/d[0]['total_ms'])))
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
protected=json.loads((root/'private/test_evidence/clock_origin_01/final_report.json').read_text())['unfinished']
assert all(sha(root/p)==v for p,v in protected.items())
native=sha(root/'build/native/RelWithDebInfo/punisher_probe.exe');assert native=='a4f463639dd06a72aa3102f5bc8b5daff36018569efc415e643b5179c764beff'
shutil.copy2(root/'build/owned_fixed_groups/Testing/Temporary/LastTest.log',out/'final_test_detail.log')
report=dict(scope='Offline synthetic untextured inputs with historical strip lengths; CPU submit and submit-plus-completion wall times, no GPU duration or game FPS.',
    variants={0:'CPU original strips',1:'CPU ideal consolidated commands',2:'GPU ideal consolidated commands',3:'Existing GPU per-strip queue',4:'Owned prepared inputs, per-strip state preparation',5:'Owned prepared inputs plus shared fixed-state construction/validation'},
    pairs=pairs,rows=rows,tests='3/3 pass12.83s; original wrong-position control fails as required; shared-state reconstruction compared byte-for-byte against fresh state in regression mode.',
    contract='Input/constants/indices/state copies survive borrowed-source mutation; textures declined. All6 variants match120 visible pixels and digest38231235d6062025.',
    limits=['Only four historical groups/1126 strips/5989 input vertices;100 repeats per row','Untextured synthetic geometry; not actual scene raster load','No runtime texture/alias mutation boundary integration','Pending ownership must be drained at CPU fallback, ordinary draws, clears, flips, readbacks, query/fence and unsupported-state boundaries before native use','Batch rejection must remain per original strip','Baseline shares copied-executor invalidation branches; no native gain inferred'],
    next='Implement and test the pending-group boundary contract in isolation; do not lower the production GPU threshold or launch a title comparison yet.',
    native_sha256=native,unfinished_preserved=True,executable_sha256=sha(root/'build/owned_fixed_groups/Release/owned_fixed_groups.exe'),
    source_receipt=json.loads((root/'build/owned_fixed_groups/generated/source_receipt.json').read_text()),
    generated={p.name:sha(p) for p in (root/'build/owned_fixed_groups/generated').iterdir() if p.is_file()})
(out/'report.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps({'pairs':pairs,'next':report['next']},indent=2))
