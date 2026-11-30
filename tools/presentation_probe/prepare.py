"""Instrument a private copy of the actual framebuffer presenter for a bounded replay."""
from pathlib import Path
import sys,hashlib,json
r=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]).resolve()
assert out.is_relative_to(r/'private/test_evidence');out.mkdir(parents=True,exist_ok=True)
p=Path(sys.argv[2]).resolve() if len(sys.argv)>2 else r/'external/xboxrecomp/src/video/fb_present.c';s=p.read_text()
def replace(a,b):
 global s
 assert s.count(a)==1,a
 s=s.replace(a,b)
replace('static uint32_t     *s_present[2];','static unsigned long long trace_id, copied_id;\nstatic LARGE_INTEGER trace_ready, copied_ready;\nstatic void trace_show(unsigned long long id, LARGE_INTEGER ready, LARGE_INTEGER begin, LARGE_INTEGER end);\nstatic uint32_t     *s_present[2];')
replace('    s_present_idx = next;','    s_present_idx = next;\n    ++trace_id; QueryPerformanceCounter(&trace_ready);')
replace('        copied = 1;','        copied = 1; copied_id=trace_id; copied_ready=trace_ready;')
replace('    if (gpu_present_active())\n        return gpu_present_frame(s_rgb);\n    gdi_blit(hwnd, hdc, bi);\n    return 0;', '''    LARGE_INTEGER begin,end; QueryPerformanceCounter(&begin);
    int paced=0;
    if (gpu_present_active()) paced=gpu_present_frame(s_rgb);
    else gdi_blit(hwnd, hdc, bi);
    QueryPerformanceCounter(&end); trace_show(copied_id,copied_ready,begin,end);
    return paced;''')
# Relative sibling header includes resolve against the original SDK include directory.
s=s.replace('#include "../nv2a/nv2a_mmio_hook.h"','#include "nv2a/nv2a_mmio_hook.h"')
(out/'fb_present.c').write_text(s)
(out/'sources.json').write_text(json.dumps({'source':str(p.relative_to(r)),'sha256':hashlib.sha256(p.read_bytes()).hexdigest(),'instrumentation':'Snapshot identity/ready QPC under existing lock; submission begin/end on window thread. CPU wall timings, not physical scanout or GPU duration.'},indent=2))
