"""Isolated real-executor descriptor experiment; production stays unchanged."""
from pathlib import Path
import hashlib,json,subprocess,sys
root=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
subprocess.run([sys.executable,str(root/'tools/executor_lto_probe/prepare.py'),str(out)],check=True)
executor=(out/'executor.c').read_text();vsh=root/'external/xboxrecomp/src/kernel/nv2a_vsh_interp.c';original=vsh.read_text()
candidate=original.replace('static uint32_t s_program_revision;', 'static uint32_t s_program_revision;\nstatic int probe_descriptor_dirty=1;')
assert candidate.count('s_program_revision++;')==3
candidate=candidate.replace('s_program_revision++;','s_program_revision++;probe_descriptor_dirty=1;')
candidate+='\n'+(Path(__file__).with_name('descriptor.inc')).read_text()
start=executor.index('static int try_program_backend(void) {');end=executor.index('\nstatic void raster_batch_program',start);body=executor[start:end]
body=body.replace('uint32_t program[136][4], instructions, count=0, n=s_gpu.idx_count;', 'const uint32_t *program;uint32_t instructions,count=0,n=s_gpu.idx_count;')
body=body.replace('instructions=nv2a_vsh_export(program,constants);','instructions=probe_program_descriptor(&program,constants,&used_inputs);')
a=body.index('    for(uint32_t i=0;i<instructions;++i) {');b=body.index('    compact=',a);body=body[:a]+body[b:]
body=body.replace('raw.program=&program[0][0]','raw.program=program')
modified=executor[:start]+body+executor[end:]
modified='extern unsigned probe_program_descriptor(const unsigned **,float [192][4],unsigned *);\n'+modified
(out/'reference.c').write_text(executor);(out/'candidate.c').write_text(modified);(out/'vsh_reference.c').write_text(original);(out/'vsh_candidate.c').write_text(candidate)
# Optional actual retained program for the first timing workload only.
if len(sys.argv)>2:
    import struct
    from collections import Counter
    sys.path.insert(0,str(root/'tools/input_footprint_probe'))
    from analyze import records
    capture=Path(sys.argv[2]);rows,_=records(capture.read_bytes())
    code=Counter(r['program'] for r in rows).most_common(1)[0][0]
    row=next(r for r in rows if r['program']==code)
    assert row['mask']==7 and len(code)==9*16
    words=struct.unpack('<36I',code)
    helper='static void title_program(void){static const uint32_t words[9][4]={'
    helper+=','.join('{'+','.join(str(x)+'u' for x in words[i:i+4])+'}' for i in range(0,36,4))
    helper+='};mask=7;for(unsigned i=0;i<9;++i)nv2a_vsh_set_instruction(i,words[i]);nv2a_vsh_set_start_slot(0); }\n'
    fixture=(out/'fixture.c').read_text().replace('static void benchmark(void){',helper+'static void benchmark(void){')
    fixture=fixture.replace('program(masks[workload]);','if(workload==0)title_program();else program(masks[workload]);')
    (out/'fixture.c').write_text(fixture)
    (out/'title_program_receipt.json').write_text(json.dumps({'capture_sha256':hashlib.sha256(capture.read_bytes()).hexdigest(),'program_sha256':hashlib.sha256(code).hexdigest(),'instructions':9,'mask':7,'occurrences':sum(r['program']==code for r in rows),'scope':'Actual retained program; synthetic attribute/index sequences and owning CPU sink, not complete game or D3D replay.'},indent=2))
(out/'descriptor_receipt.json').write_text(json.dumps({'vsh_source_sha256':hashlib.sha256(vsh.read_bytes()).hexdigest(),'generated':{n:hashlib.sha256((out/n).read_bytes()).hexdigest() for n in ['reference.c','candidate.c','vsh_reference.c','vsh_candidate.c','fixture.c']},'scope':'Cached host-owned program length/input mask with explicit invalidation at all program mutations. Constants and vertex bytes read fresh. No renderer modification or production integration.'},indent=2))
