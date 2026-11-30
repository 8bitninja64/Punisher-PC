"""Generate the tested renderer-owned variant for an isolated native trial."""
from pathlib import Path
import difflib
import hashlib
import json
import subprocess
import sys

root = Path(__file__).resolve().parents[2]
tool = Path(__file__).parent
out = Path(sys.argv[1]).resolve()
assert out.is_relative_to(root / 'private/test_evidence')
out.mkdir(parents=True, exist_ok=False)
subprocess.run([sys.executable, str(tool / 'prepare.py'), str(out / 'generated')], check=True)

def replace_once(text, before, after):
    assert text.count(before) == 1, before
    return text.replace(before, after)

r = (out / 'generated/renderer.cpp').read_text()
# Remove fixture entry points; native selection happens once during registration.
r = r[:r.index('\nextern "C" void fixed_renderer_append(int enabled)')]
r = 'extern "C" void probe_fixed_state_report(void);\n' + r
r = replace_once(r,
    'if(fixed&&fixed[0]==\'1\')nv2a_backend_register_fixed_callback(fixed_callback,256);',
    '''if(fixed&&fixed[0]=='1'){
        const char *trial=std::getenv("PUNISHER_FIXED_BATCH_TRIAL");
        probe_fixed_append_enabled=trial&&trial[0]=='1';
        nv2a_backend_register_fixed_callback(fixed_callback,probe_fixed_append_enabled?0:256);
        std::fprintf(stderr,"[FIXED TRIAL] enabled=%d minimum=%u\\n",int(probe_fixed_append_enabled),probe_fixed_append_enabled?0u:256u);
    }''')
r = replace_once(r, '    void shutdown() {',
    '''    void shutdown() {
    if(std::getenv("PUNISHER_FIXED_TRIAL_AUDIT")){
        std::fprintf(stderr,"[FIXED TRIAL] appends=%llu draws=%llu vertices=%llu\\n",probe_fixed_append_hits,fixed_draws,fixed_vertices);
        probe_fixed_state_report();
    }''')
# Correct the diagnostic's historical hard-coded threshold label.
r = r.replace('minimum=256 indices=768 (cumulative)', 'native trial cumulative')

s = (out / 'generated/nv2a_pb_exec.c').read_text()
# Native work stays in the existing renderer queue. Remove EVERY external
# collector hook and restore the original software-flush ordering exactly.
s = replace_once(s, 'static void owned_flush(void);\nstatic void owned_boundary(void);\n', '')
for hook in [
    '\n    owned_boundary(); /* Before ordinary/software fallback can overtake owned work. */',
    '\n    owned_boundary(); /* Before program inputs or target aliases are consumed. */',
    '\n    owned_boundary();',
]:
    s = replace_once(s, hook, '')
s = replace_once(s,
    'if(s_xfq_n)xf_queue_flush(); /* Fixed siblings are owned; retain compatible group. */',
    'nv2a_pb_exec_flush(); /* Drain software work; the backend owns queued inputs. */')
assert 'owned_boundary' not in s and 'owned_flush' not in s
anchor = 'uint32_t minimum_vertices) { s_fixed_draw=draw; s_fixed_min_vertices=minimum_vertices; }'
s = replace_once(s, anchor, '''uint32_t minimum_vertices) {
    const char *trial=getenv("PUNISHER_FIXED_BATCH_TRIAL");
    owned_state_cache_enabled=trial&&trial[0]=='1';owned_state_dirty=1;
    s_fixed_draw=draw;s_fixed_min_vertices=minimum_vertices;
}''')
s += '''\nvoid probe_fixed_state_report(void){
    fprintf(stderr,"[FIXED TRIAL] state_builds=%u state_hits=%u\\n",owned_state_builds,owned_state_hits);
}\n'''

sources = [(root / 'src/renderer/d3d11_renderer.cpp', r, 'renderer'),
           (root / 'external/xboxrecomp/src/kernel/nv2a_pb_exec.c', s, 'executor')]
for source, candidate, name in sources:
    (out / (name + '.original')).write_bytes(source.read_bytes())
    (out / (name + '.candidate')).write_text(candidate)
    (out / (name + '.patch')).write_text(''.join(difflib.unified_diff(
        source.read_text().splitlines(True), candidate.splitlines(True),
        fromfile='a/' + source.relative_to(root).as_posix(),
        tofile='b/' + source.relative_to(root).as_posix())))
sha = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
(out / 'manifest.json').write_text(json.dumps({
    'experiment': 'fixed_renderer_append',
    'scope': 'Isolated opt-in shared fixed state and renderer-owned append; original flush semantics; no normal-play integration.',
    'sources': {p.relative_to(root).as_posix(): sha(p) for p, _, _ in sources},
    'diagnostic_source_sha256': {p.relative_to(root).as_posix(): sha(p) for p in tool.iterdir() if p.is_file()},
}, indent=2))
# Keep private experiment settings out of the production benchmark harness.
runner = (root / 'scripts/benchmark_checkpoint.py').read_text()
runner = replace_once(runner, 'ROOT = Path(__file__).resolve().parents[1]',
                      'ROOT = Path(' + repr(str(root)) + ')\nimport sys\nsys.path.insert(0,str(ROOT/"scripts"))')
runner = replace_once(runner, "    if args.active_workload:\n        settings['RECOMP_PAD_LIVE']", '''    for key in ['PUNISHER_FIXED_BATCH_TRIAL','PUNISHER_FIXED_TRIAL_AUDIT','PUNISHER_FIXED_STATE_CACHE_TEST']:
        if key in os.environ: settings[key]=os.environ[key]
    if args.active_workload:
        settings['RECOMP_PAD_LIVE']''')
(out / 'runner.py').write_text(runner)
print(out)
