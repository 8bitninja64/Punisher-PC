"""Retain replay results and historical key evidence without running the game."""
from pathlib import Path
from collections import Counter
import hashlib,json,re,statistics,sys
root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root/'tools/input_footprint_probe'))
from analyze import records
out=root/'private/test_evidence/vertex_lease_01'
capture=root/'private/test_evidence/input_footprint_native_01/inputs.bin'
rows,_=records(capture.read_bytes());seen={};distance=Counter();reused_bytes=eligible=0
for ordinal,row in enumerate(rows):
    if not(row['mask']==7 and row['compact'] and not row['inline']):continue
    eligible+=1
    key=(row['primitive'],row['mask'],tuple(row['attrs'][:3]),tuple(row['vertex_indices'][s] for s in row['stream']))
    if key in seen:
        old,inputs=seen[key]
        if inputs!=row['inputs']:raise ValueError('Repeated key changed decoded data')
        distance[ordinal-old]+=1;reused_bytes+=len(inputs)
    seen[key]=(ordinal,row['inputs'])
log=(out/'replay_final.log').read_text(encoding='utf-8-sig')
assert 'qualification=pass draws=477 mutation_misses=331' in log
results=[dict(cold_cache=int(c),order=int(o),candidate=int(a),repeats=int(n),wall_ms=float(ms),hits=int(h),misses=int(m)) for c,o,a,n,ms,h,m in re.findall(r'cold_cache=(\d+) order=(\d+) candidate=(\d+) repeats=(\d+) wall_ms=([\d.]+) hits=(\d+) misses=(\d+)',log)]
assert len(results)==16
pairs=[]
for cold in (0,1):
    for order in range(4):
        selected={r['candidate']:r for r in results if r['cold_cache']==cold and r['order']==order}
        base,trial=selected[0],selected[1]
        pairs.append(dict(cold_cache=cold,order=order,reference_ms=base['wall_ms'],candidate_ms=trial['wall_ms'],wall_reduction_percent=100*(1-trial['wall_ms']/base['wall_ms'])))
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
protected=json.loads((root/'private/test_evidence/clock_origin_01/final_report.json').read_text())['unfinished']
assert all(sha(root/p)==v for p,v in protected.items())
native=sha(root/'build/native/RelWithDebInfo/punisher_probe.exe')
assert native=='a4f463639dd06a72aa3102f5bc8b5daff36018569efc415e643b5179c764beff'
report=dict(scope='Historical reconstructed CPU decode replay with actual renderer leases, not GPU duration or current native performance. One process, fixed CPU affinity, alternating order.',
    decision='Do not integrate: warm reuse helps but cold sequence loses; live page mutation/reuse rate is unknown.',
    capture_sha256=sha(capture),capture_executable='96d66098dd0a62743ac58dbdd8fc34cac1440b1238c61e2afd990c31f6946f7c',
    historical_key_audit=dict(eligible_callbacks=eligible,distinct_keys=len(seen),repeat_callbacks=sum(distance.values()),repeat_decoded_bytes=reused_bytes,callback_distances=dict(distance),frame_ids_available=False),
    qualification='Exact decoded outputs on reference, cold, warm and same-value alias-write passes. 331 misses after writes. Separate actual alias/concurrency tests 2/2.',
    exclusions=['No GPU work timed','No fresh native capture','No actual game-thread write contention measured','Protection pages already armed before timing','Cold cache includes entry clearing and allocation; not a predicted game miss-rate distribution','Warm repeats reuse a fixed historical sequence with no timed writes','Owned index input already deduplicated; upstream deduplication cost is not measured'],
    measurements=results,pairs=pairs,native_sha256=native,unfinished=protected,
    sources={str(p.relative_to(root)):sha(p) for p in sorted((root/'tools/vertex_lease_probe').glob('*')) if p.is_file()},
    fixture_sha256=sha(root/'build/vertex_lease_probe/Release/vertex_lease_probe.exe'),
    generated_receipt=json.loads((root/'build/vertex_lease_probe/generated/receipt.json').read_text()))
(out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(dict(decision=report['decision'],historical_key_audit=report['historical_key_audit'],pairs=pairs),indent=2))
