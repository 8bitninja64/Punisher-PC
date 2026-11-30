"""Reproduce the qualified clock candidate launcher; preserve the previous entry point."""
from pathlib import Path
import hashlib,json
root=Path(__file__).resolve().parents[2]
archive=root/'private/test_evidence/clock_conversion_native_01'
expected='78e46e4ac4d5deab6fbc456cc3c8146da26142eaac731719f5e1bfee79d83126'
if not json.loads((archive/'qualification.json').read_text())['accepted']:
    raise ValueError('Candidate has not passed qualification')
if hashlib.sha256((archive/'native/punisher_probe.exe').read_bytes()).hexdigest()!=expected:
    raise ValueError('Executable differs from qualified build')
s=(root/'private/test_evidence/frame_pacing_event_01/play_candidate.py').read_text().replace('frame_pacing_event_01','clock_conversion_native_01')
a="('external/xboxrecomp/src/video/fb_present.c','presenter')"
if s.count(a)!=1:raise ValueError('Presenter launcher shape changed')
s=s.replace(a,a+",('external/xboxrecomp/src/kernel/kernel_bridge.c','bridge')")
a='    exe_hash = digest(exe)'
if s.count(a)!=1:raise ValueError('Executable gate shape changed')
s=s.replace(a,a+"\n    if exe_hash != '"+expected+"':\n        raise ValueError('Executable differs from qualified clock candidate')")
p=archive/'play_candidate.py'
if p.exists() and p.read_text()!=s:raise ValueError('Refusing to overwrite different launcher')
if not p.exists():p.write_text(s)
print(p)
