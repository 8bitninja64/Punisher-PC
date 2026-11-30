"""Prepare receipt-qualified runner for isolated PFB service trials."""
from pathlib import Path
import sys
r=Path(__file__).resolve().parents[2];o=Path(sys.argv[1]).resolve()
assert o.is_relative_to(r/"private/test_evidence")
runner=(r/'scripts/benchmark_checkpoint.py').read_text();a='ROOT = Path(__file__).resolve().parents[1]';assert runner.count(a)==1
runner=runner.replace(a,'ROOT = Path('+repr(str(r))+')\nimport sys\nsys.path.insert(0,str(ROOT/"scripts"))')
a="    if args.active_workload:\n        settings['RECOMP_PAD_LIVE']";assert runner.count(a)==1
runner=runner.replace(a,"    for key in ['PUNISHER_PFB_SERVICE','PUNISHER_PFB_SERVICE_AUDIT']:\n        if os.environ.get(key)=='1':settings[key]='1'\n"+a)
a="    out=PRIVATE/'test_evidence'/args.name";assert runner.count(a)==1
runner=runner.replace(a,"    if not receipt or receipt.get('pfb_service') is not True:\n        raise ValueError('Explicit PFB service experiment receipt required')\n"+a)
a="    if args.register_span_audit: report['profile']=True";assert runner.count(a)==1
runner=runner.replace(a,a+"\n    report['pfb_service']=settings.get('PUNISHER_PFB_SERVICE')=='1'\n    if settings.get('PUNISHER_PFB_SERVICE_AUDIT')=='1':report['profile']=True")
(o/'runner.py').write_text(runner)
print(o)
