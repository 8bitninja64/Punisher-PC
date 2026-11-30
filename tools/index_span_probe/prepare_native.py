"""Prepare the qualified index candidate; guarded builder restores normal files."""
from pathlib import Path
import difflib,hashlib,json,subprocess,sys
r=Path(__file__).resolve().parents[2];tool=Path(__file__).parent;o=Path(sys.argv[1]).resolve();assert o.is_relative_to(r/'private/test_evidence');o.mkdir(exist_ok=False)
subprocess.run([sys.executable,str(tool/'prepare.py'),str(o/'generated')],check=True)
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
original=r/'external/xboxrecomp/src/kernel/nv2a_pb_scan.c';s=original.read_text()
generated=(o/'generated/scanner.c').read_text();a=generated.index('        if(probe_index_enabled &&');b=generated.index('    while (s_pend_left',a);block=generated[a:b].replace('probe_index_enabled','index_span_enabled').replace('probe_index_span','nv2a_pb_exec_index_span')
block=block.replace('if(done){','if(done){if(index_span_audit){++index_span_deliveries;index_span_words+=done;}')
anchor='    while (s_pend_left && s_get < PB_RAM_BYTES && s_get != put) {';assert s.count(anchor)==1
s=s.replace(anchor,block+anchor)
s='static int index_span_enabled=-1,index_span_audit;\nstatic unsigned long long index_span_deliveries,index_span_words,index_span_packets,index_span_declared_words;\n'+s
anchor='static void pb_consume(const uint8_t *mem, uint32_t put, uint32_t *words)\n{';assert s.count(anchor)==1
s=s.replace(anchor,anchor+'''
    if(index_span_enabled<0){const char *v=getenv("PUNISHER_INDEX_SPANS");index_span_enabled=v&&!strcmp(v,"1");v=getenv("PUNISHER_INDEX_SPAN_AUDIT");index_span_audit=v&&!strcmp(v,"1");}
    if(index_span_audit && s_exec_enabled && s_pend_noninc && !s_pend_subch && !s_pend_i && s_pend_left>=4 && s_get!=put && (s_pend_method==0x1800||s_pend_method==0x1808)){++index_span_packets;index_span_declared_words+=s_pend_left;}
''')
anchor='void nv2a_pb_scan_report(void)\n{';assert s.count(anchor)==1
s=s.replace(anchor,anchor+'\n    if(index_span_audit)fprintf(stderr,"[INDEX SPANS] enabled=%d declared_packets=%llu declared_words=%llu deliveries=%llu words=%llu\\n",index_span_enabled,index_span_packets,index_span_declared_words,index_span_deliveries,index_span_words);')
executor=r/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c';span=(tool/'span.inc').read_text().split('void probe_index_seed')[0].replace('probe_index_span','nv2a_pb_exec_index_span')
files=[(r/'src/renderer/d3d11_renderer.cpp',None,'renderer'),(executor,executor.read_text()+'\n'+span,'executor'),(original,s,'scanner')]
for p,candidate,name in files:
 (o/(name+'.original')).write_bytes(p.read_bytes())
 if candidate is None:(o/(name+'.candidate')).write_bytes(p.read_bytes())
 else:
  (o/(name+'.candidate')).write_text(candidate)
  (o/(name+'.patch')).write_text(''.join(difflib.unified_diff(p.read_text().splitlines(True),candidate.splitlines(True),fromfile='a/'+p.relative_to(r).as_posix(),tofile='b/'+p.relative_to(r).as_posix())))
manifest=dict(experiment='index_packet_spans',scope='Isolated >=4-word nonincrementing16/32-bit index packet delivery; default off, per-packet guard, preserved scalar boundaries. No normal-play integration.',normal_sha256=sha(r/'build/native/RelWithDebInfo/punisher_probe.exe'),sources={p.relative_to(r).as_posix():sha(p) for p,_,_ in files},diagnostic_source_sha256={p.relative_to(r).as_posix():sha(p) for p in tool.iterdir() if p.is_file()})
(o/'manifest.json').write_text(json.dumps(manifest,indent=2))
runner=(r/'scripts/benchmark_checkpoint.py').read_text();a='ROOT = Path(__file__).resolve().parents[1]';assert runner.count(a)==1
runner=runner.replace(a,'ROOT = Path('+repr(str(r))+')\nimport sys\nsys.path.insert(0,str(ROOT/"scripts"))')
a="    if args.active_workload:\n        settings['RECOMP_PAD_LIVE']";assert runner.count(a)==1
runner=runner.replace(a,"    for key in ['PUNISHER_INDEX_SPANS','PUNISHER_INDEX_SPAN_AUDIT']:\n        if os.environ.get(key)=='1':settings[key]='1'\n"+a)
a="    out=PRIVATE/'test_evidence'/args.name";assert runner.count(a)==1
runner=runner.replace(a,"    if not receipt or receipt.get('index_packet_spans') is not True:\n        raise ValueError('Explicit index packet experiment receipt required')\n"+a)
a="    if args.register_span_audit: report['profile']=True";assert runner.count(a)==1
runner=runner.replace(a,a+"\n    report['index_packet_spans']=settings.get('PUNISHER_INDEX_SPANS')=='1'\n    if settings.get('PUNISHER_INDEX_SPAN_AUDIT')=='1':report['profile']=True")
(o/'runner.py').write_text(runner);print(o)
