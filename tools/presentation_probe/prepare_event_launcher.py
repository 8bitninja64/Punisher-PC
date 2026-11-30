"""Generate the validated event-presenter play launcher without replacing the backup."""
from pathlib import Path
import hashlib,json

ROOT=Path(__file__).resolve().parents[2]
EVIDENCE=ROOT/'private/test_evidence/frame_pacing_event_01'

def prepare():
    exe=EVIDENCE/'native/punisher_probe.exe'
    expected='0237c49f3c4bac0cc795c605c6c16b02a3e76377d3b7509a82c3018c7dace449'
    if hashlib.sha256(exe.read_bytes()).hexdigest()!=expected:raise ValueError('Candidate differs from qualified executable')
    receipt=json.loads(exe.with_suffix('.exe.build.json').read_text())
    source='external/xboxrecomp/src/video/fb_present.c'
    if receipt['experiment_source_sha256'].get(source)!=hashlib.sha256((EVIDENCE/'presenter.candidate').read_bytes()).hexdigest():
        raise ValueError('Presenter source receipt mismatch')
    text=(ROOT/'private/test_evidence/controller_sdl_01/play_candidate.py').read_text().replace('controller_sdl_01','frame_pacing_event_01')
    replacements={
        "    parser.add_argument('--xinput-only', action='store_true')":
        "    parser.add_argument('--xinput-only', action='store_true')\n    parser.add_argument('--gdi-present', action='store_true', help='Previous GDI presenter reference')",
        "    env['PUNISHER_RAW_PROGRAM']='1'":
        "    env['PUNISHER_RAW_PROGRAM']='1'\n    env['RECOMP_D3D_PRESENT']='0' if args.gdi_present else '1'\n    env['RECOMP_PRESENT_VSYNC']='1'\n    if not args.gdi_present:env['RECOMP_PRESENT_ON_CHANGE']='1'",
        "('external/xboxrecomp/src/kernel/nv2a_backend.h','backend_header')":
        "('external/xboxrecomp/src/kernel/nv2a_backend.h','backend_header'),('external/xboxrecomp/src/video/fb_present.c','presenter')",
    }
    for old,new in replacements.items():
        if text.count(old)!=1:raise ValueError('Launcher source shape changed')
        text=text.replace(old,new)
    target=EVIDENCE/'play_candidate.py'
    if target.exists() and target.read_text()!=text:raise ValueError('Refusing to replace a different launcher')
    if not target.exists():target.write_text(text)
    print(target)

if __name__=='__main__':prepare()
