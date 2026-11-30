"""Prepare a default-off diagnostic; use the existing restoring native builder."""
from pathlib import Path
import difflib,hashlib,json,subprocess,sys
r=Path(__file__).resolve().parents[2];tool=Path(__file__).parent;o=Path(sys.argv[1]).resolve()
assert o.is_relative_to(r/'private/test_evidence');o.mkdir(exist_ok=False)
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
subprocess.run([sys.executable,str(tool/'prepare.py'),str(o/'generated')],check=True)
executor=r/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c'
candidate=(o/'generated/candidate.c').read_text()
candidate=candidate.replace('static int probe_decode_enabled=-1;','static int probe_decode_enabled=-1,probe_decode_audit;\nstatic unsigned long long probe_decode_batches,probe_decode_vertices;')
anchor='probe_decode_enabled=v&&!strcmp(v,"1");}'
assert candidate.count(anchor)==1
candidate=candidate.replace(anchor,'probe_decode_enabled=v&&!strcmp(v,"1");v=getenv("PUNISHER_BATCH_DECODE_AUDIT");probe_decode_audit=v&&!strcmp(v,"1");}')
anchor='    return vertices;\n}\nstatic int try_program_backend'
assert candidate.count(anchor)==1
candidate=candidate.replace(anchor,'    if(probe_decode_audit){++probe_decode_batches;probe_decode_vertices+=vertices;}\n'+anchor)
anchor='void nv2a_pb_exec_report(void)\n{'
assert candidate.count(anchor)==1
candidate=candidate.replace(anchor,anchor+'\n    if(probe_decode_audit)fprintf(stderr,"[BATCH DECODE] batches=%llu vertices=%llu\\n",probe_decode_batches,probe_decode_vertices);')
files=[(r/'src/renderer/d3d11_renderer.cpp',None,'renderer'),(executor,candidate,'executor')]
for p,c,name in files:
    (o/(name+'.original')).write_bytes(p.read_bytes())
    if c is None:(o/(name+'.candidate')).write_bytes(p.read_bytes())
    else:
        (o/(name+'.candidate')).write_text(c)
        (o/(name+'.patch')).write_text(''.join(difflib.unified_diff(p.read_text().splitlines(True),c.splitlines(True),fromfile='a/'+p.relative_to(r).as_posix(),tofile='b/'+p.relative_to(r).as_posix())))
manifest=dict(experiment='batch_format_decode',scope='Default-off mask7 batch-specialized decoding with fresh guest inputs, exact bounds and scalar fallback. Isolated native experiment, not production integration.',normal_sha256=sha(r/'build/native/RelWithDebInfo/punisher_probe.exe'),normal_backup=str(r/'private/test_evidence/index_span_native_01/normal'),sources={p.relative_to(r).as_posix():sha(p) for p,_,_ in files},diagnostic_source_sha256={p.relative_to(r).as_posix():sha(p) for p in tool.iterdir() if p.is_file()})
(o/'manifest.json').write_text(json.dumps(manifest,indent=2))
runner=(r/'scripts/benchmark_checkpoint.py').read_text();a='ROOT = Path(__file__).resolve().parents[1]';assert runner.count(a)==1
runner=runner.replace(a,'ROOT = Path('+repr(str(r))+')\nimport sys\nsys.path.insert(0,str(ROOT/"scripts"))')
a="    if args.active_workload:\n        settings['RECOMP_PAD_LIVE']";assert runner.count(a)==1
runner=runner.replace(a,"    for key in ['PUNISHER_BATCH_DECODE','PUNISHER_BATCH_DECODE_AUDIT']:\n        if os.environ.get(key)=='1':settings[key]='1'\n"+a)
a="    out=PRIVATE/'test_evidence'/args.name";assert runner.count(a)==1
runner=runner.replace(a,"    if not receipt or receipt.get('batch_format_decode') is not True:\n        raise ValueError('Explicit batch-format experiment receipt required')\n"+a)
a="    if args.register_span_audit: report['profile']=True";assert runner.count(a)==1
runner=runner.replace(a,a+"\n    report['batch_format_decode']=settings.get('PUNISHER_BATCH_DECODE')=='1'\n    if settings.get('PUNISHER_BATCH_DECODE_AUDIT')=='1':report['profile']=True")
(o/'runner.py').write_text(runner)
print(o)
