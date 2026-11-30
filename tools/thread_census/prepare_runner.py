"""Copy benchmark runner with external observer only; native executable unchanged."""
from pathlib import Path
import hashlib,json,sys
r=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]).resolve();assert out.is_relative_to(r/'private/test_evidence');out.mkdir(exist_ok=False)
source=(r/'scripts/benchmark_checkpoint.py').read_text()
anchor='ROOT = Path(__file__).resolve().parents[1]';assert source.count(anchor)==1
source=source.replace(anchor,'ROOT = Path('+repr(str(r))+')\nimport sys\nsys.path.insert(0,str(ROOT/"scripts"))\nsys.path.insert(0,str(ROOT/"tools/thread_census"))\nfrom monitor import Monitor')
anchor="    (out/'manifest.json').write_text";assert source.count(anchor)==1
source=source.replace(anchor,"    report['profile']=True\n    report['all_thread_census']=True\n"+anchor)
anchor='        captured=False';assert source.count(anchor)==1
source=source.replace(anchor,'        census_monitor=Monitor(process,out)\n'+anchor)
anchor="    report['elapsed_seconds']=time.monotonic()-started";assert source.count(anchor)==1
source=source.replace(anchor,"    report['thread_census_summary']=census_monitor.finish()\n"+anchor)
(out/'runner.py').write_text(source)
receipt={'native_changed':False,'benchmark_source_sha256':hashlib.sha256((r/'scripts/benchmark_checkpoint.py').read_bytes()).hexdigest(),'tool_sources':{p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in Path(__file__).parent.glob('*.py')},'question':'Which native threads account for CPU outside the game and graphics workers? Start addresses identify ownership, not exclusive hot functions or tail causation.'}
(out/'manifest.json').write_text(json.dumps(receipt,indent=2));print(out)
