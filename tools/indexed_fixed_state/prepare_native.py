"""Prepare opt-in native indexed-state candidate; restore/build via existing wrapper."""
from pathlib import Path
import difflib,hashlib,json,subprocess,sys
root=Path(__file__).resolve().parents[2];tool=Path(__file__).parent;out=Path(sys.argv[1]).resolve()
subprocess.run([sys.executable,str(root/'tools/owned_fixed_groups/prepare_native.py'),str(out)],check=True)
subprocess.run([sys.executable,str(tool/'prepare.py'),str(out/'indexed')],check=True)
def once(s,a,b):
 assert s.count(a)==1,a
 return s.replace(a,b)
r=(out/'indexed/renderer.cpp').read_text()
r=r[:r.index('\nextern "C" void fixed_renderer_append(int enabled)')]
r=once(r,'static bool indexed_fixed_enabled=true,','static bool indexed_fixed_enabled=false,')
r='extern "C" void probe_fixed_state_report(void);\n'+r
r=once(r,"if(fixed&&fixed[0]=='1')nv2a_backend_register_fixed_callback(fixed_callback,256);",'''if(fixed&&fixed[0]=='1'){
        const char *trial=std::getenv("PUNISHER_FIXED_BATCH_TRIAL");
        indexed_fixed_enabled=trial&&trial[0]=='1';
        nv2a_backend_register_fixed_callback(fixed_callback,indexed_fixed_enabled?0:256);
        std::fprintf(stderr,"[INDEXED FIXED] enabled=%d capacity=60\\n",int(indexed_fixed_enabled));
    }''')
anchor='            if(fixed_draws)std::fprintf(stderr,'
r=once(r,anchor,'''            if(std::getenv("PUNISHER_FIXED_TRIAL_AUDIT")){
                std::fprintf(stderr,"[INDEXED FIXED] flushes=%llu state_bytes=%llu appends=%llu\\n",indexed_fixed_flushes,indexed_fixed_state_bytes,probe_fixed_append_hits);
                probe_fixed_state_report();
            }
'''+anchor)
r=r.replace('minimum=256 indices=768 (cumulative)','indexed trial cumulative')
(out/'renderer.candidate').write_text(r)
source=root/'src/renderer/d3d11_renderer.cpp'
(out/'renderer.patch').write_text(''.join(difflib.unified_diff(source.read_text().splitlines(True),r.splitlines(True),fromfile='a/src/renderer/d3d11_renderer.cpp',tofile='b/src/renderer/d3d11_renderer.cpp')))
m=json.loads((out/'manifest.json').read_text());m['experiment']='indexed_fixed_state';m['scope']='Isolated opt-in per-vertex fixed-state indexing with renderer-owned immutable state tables; no production integration.'
m['diagnostic_source_sha256'].update({p.relative_to(root).as_posix():hashlib.sha256(p.read_bytes()).hexdigest() for p in tool.iterdir() if p.is_file()})
(out/'manifest.json').write_text(json.dumps(m,indent=2))
