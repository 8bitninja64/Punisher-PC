"""Record boundary tests and the distinct renderer-owned append measurement."""
from pathlib import Path
import hashlib,json,shutil
root=Path(__file__).resolve().parents[2];out=root/'private/test_evidence/owned_fixed_boundaries_01'
log=(out/'renderer_bench.log').read_text();rows=[json.loads(line) for line in log.splitlines() if line.startswith('{')]
assert len(rows)==28 and len({row['digest'] for row in rows})==1
assert 'variant=6 builds=4 hits=1122 groups=0 renderer_appends=1122' in log
pairs=[]
for round in range(4):
 d={r['variant']:r for r in rows if r['round']==round};assert set(d)==set(range(7))
 pairs.append(dict(round=round,cpu_ms=d[0]['total_ms'],renderer_ms=d[6]['total_ms'],reduction_percent=100*(1-d[6]['total_ms']/d[0]['total_ms'])))
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
normal=sha(root/'build/native/RelWithDebInfo/punisher_probe.exe');assert normal=='a4f463639dd06a72aa3102f5bc8b5daff36018569efc415e643b5179c764beff'
protected=json.loads((root/'private/test_evidence/clock_origin_01/final_report.json').read_text())['unfinished'];assert all(sha(root/p)==v for p,v in protected.items())
detail=root/'build/owned_fixed_groups/Testing/Temporary/LastTest.log';shutil.copy2(detail,out/'renderer_test_detail.log')
report=dict(scope='Copied executor/renderer only; seven synthetic strip variants. No native run, FPS claim or GPU-duration measurement.',pairs=pairs,
    tests='6/6 pass23.03s; eight actual command-boundary scenarios; required missing-drain failure; exact shared-state comparisons; real physical/tiled alias and native-I/O texture mutations.',
    legacy_applicability=json.loads((out/'applicability.json').read_text()),
    renderer_variant='Variant6 leaves ownership in the existing renderer queue. Full draw(s,b,true) target/texture/state validation remains on every append; flush invalidates the append attempt. Supports textured draws without borrowing resources.',
    alias_gate='Fast append exercised. Two blue textured draws remain blue after tiled-alias mutation; later draw is red. CPU target alias reads see pending output without explicit finish. Native-I/O texture update produces green.',
    limits=['Timed geometry is still synthetic/untextured and only120 visible pixels','Historical groups are all textured; actual game benefit must be measured','No production threshold or launcher change','External collector remains ineligible; only renderer-owned variant can advance'],
    next='Prepare isolated native shared-state plus renderer-append candidate, validate GPU admission/scene and compare against CPU control before any production integration.',
    native_sha256=normal,unfinished_preserved=True,fixture_sha256=sha(root/'build/owned_fixed_groups/Release/owned_fixed_groups.exe'),alias_fixture_sha256=sha(root/'build/owned_fixed_groups/Release/fixed_append_alias.exe'),
    sources={p.name:sha(p) for p in Path(__file__).parent.iterdir() if p.is_file()},generated={p.name:sha(p) for p in (root/'build/owned_fixed_groups/generated').iterdir() if p.is_file()})
(out/'report.json').write_text(json.dumps(report,indent=2)+'\n');print(json.dumps({'pairs':pairs,'next':report['next']},indent=2))
