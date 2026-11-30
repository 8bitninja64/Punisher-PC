"""Summarize the predeclared cache gate, retaining failed reverse evidence."""
from pathlib import Path
import hashlib,json,shutil
root=Path(__file__).resolve().parents[2];out=root/'private/test_evidence/decoded_cache_build_01'
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
pairs=[]
for suffix in ['01','02']:
 p=json.loads((out/('pair_'+suffix+'.json')).read_text());r={v['mode']:v['metrics'] for v in p['results']};c,t=r['control'],r['candidate']
 pairs.append(dict(order=suffix,passes=p['passes'],control_mean_ms=c['mean_ms'],candidate_mean_ms=t['mean_ms'],
    control_p95_ms=c['p95_ms'],candidate_p95_ms=t['p95_ms'],mean_reduction_percent=100*(1-t['mean_ms']/c['mean_ms']),
    p95_reduction_percent=100*(1-t['p95_ms']/c['p95_ms']),
    graphics_thread_cpu_saved_ms_per_frame=(c['totals']['gpu_thread_cpu_ms']-t['totals']['gpu_thread_cpu_ms'])/600))
normal=sha(root/'build/native/RelWithDebInfo/punisher_probe.exe');assert normal=='a4f463639dd06a72aa3102f5bc8b5daff36018569efc415e643b5179c764beff'
protected=json.loads((root/'private/test_evidence/clock_origin_01/final_report.json').read_text())['unfinished'];assert all(sha(root/p)==v for p,v in protected.items())
manifest=json.loads((out/'manifest.json').read_text());assert all(sha(root/p)==v for p,v in manifest['sources'].items())
assert sha(Path(__file__).with_name('cache.inc'))==manifest['diagnostic_source_sha256']['tools/vertex_lease_probe/cache.inc']
verification=json.loads((root/'private/test_evidence/decoded_cache_verify_01/verification.json').read_text())
shutil.copy2(root/'build/vertex_lease_probe/Testing/Temporary/LastTest.log',out/'final_ctest.log')
report=dict(decision='Reject normal-play integration: predeclared forward/reverse mean-and-p95 gate failed.',pairs=pairs,
    exact_native_verification=verification,final_isolated_tests='4/4 pass,12.16s; includes actual blocked writer and GPU ownership exclusion.',
    current_normal_sha256=normal,unfinished_preserved=True,production_sources_restored=True,
    scope='Four same-executable quiet600-frame runs. CPU wall frame times and graphics-thread CPU time are separate; no GPU duration measurement. Do not add their savings or compare to historical absolute FPS. No sustained/combat acceptance.',
    next='Do not tune or promote this cache on hit rate alone. Reuse existing graphics-thread evidence to identify a larger repeated cost before another native candidate.',
    provenance={p.name:sha(p) for p in out.glob('pair_*.json')})
(out/'comparison_summary.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps(report,indent=2))
