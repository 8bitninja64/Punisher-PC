"""Copy protected fixture sources without editing them; add actual ownership."""
from pathlib import Path
import hashlib,json,subprocess,sys
root=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
old=root/'tools/fixed_function_probe';tool=Path(__file__).parent
subprocess.run([sys.executable,str(old/'prepare.py'),str(out)],check=True)
renderer=(root/'src/renderer/d3d11_renderer.cpp').read_text()
renderer='static bool probe_fixed_append_enabled=false;\nstatic unsigned long long probe_fixed_append_hits=0;\n'+renderer
anchor='        float constants[192][4]{};std::memcpy(constants,fixed.constants,NV2A_FIXED_CONSTANTS*16);';assert renderer.count(anchor)==1
renderer=renderer.replace(anchor,(tool/'renderer_append.inc').read_text()+'\n'+anchor)
renderer+='\nextern "C" void fixed_renderer_append(int enabled){RendererLock lock;if(renderer)renderer->sync();probe_fixed_append_enabled=enabled!=0;probe_fixed_append_hits=0;}\nextern "C" unsigned long long fixed_renderer_append_hits(){return probe_fixed_append_hits;}\n'
(out/'renderer.cpp').write_text(renderer)
alias=(root/'tests/test_resource_alias.cpp').read_text()
anchor='extern "C" void nv2a_backend_register_fixed_callback(int(*)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aFixedBatch*),uint32_t){}';assert alias.count(anchor)==1
alias=alias.replace(anchor,'static int (*fixed_draw)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aFixedBatch*);\nextern "C" void fixed_renderer_append(int);\nextern "C" unsigned long long fixed_renderer_append_hits();\nextern "C" void nv2a_backend_register_fixed_callback(int(*f)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aFixedBatch*),uint32_t){fixed_draw=f;}')
alias=alias.replace('probe_renderer_init();','_putenv_s("PUNISHER_RESIDENT_FIXED","1");probe_renderer_init();')
anchor=' if(host_io)host_io(reinterpret_cast<void*>(offset+0x80220000),16,1);';assert alias.count(anchor)==1
alias=alias.replace(anchor,(tool/'alias_checks.inc').read_text()+'\n'+anchor);(out/'alias.cpp').write_text(alias)
executor=(root/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c').read_text()
executor='static void owned_flush(void);\nstatic void owned_boundary(void);\nstatic int owned_state_cache_enabled,owned_state_dirty=1;\nstatic unsigned owned_state_builds,owned_state_hits;\n'+executor
anchor='void nv2a_pb_exec_flush(void)\n{';assert executor.count(anchor)==1
executor=executor.replace(anchor,anchor+'\n    owned_boundary();')
# The successful fixed path must drain only preceding software triangles;
# its pending owned siblings remain eligible for grouping. Every public flush
# and the program/fallback paths retain the full ownership boundary.
start=executor.index('static int try_fixed_backend(void)');end=executor.index('static int try_program_backend(void)',start)
piece=executor[start:end];anchor='nv2a_pb_exec_flush(); /* Drain software work; the backend owns queued inputs. */';assert piece.count(anchor)==1
piece=piece.replace(anchor,'if(s_xfq_n)xf_queue_flush(); /* Fixed siblings are owned; retain compatible group. */')
executor=executor[:start]+piece+executor[end:]
anchor='    else if(s_fixed_draw && try_fixed_backend())return;';assert executor.count(anchor)==1
executor=executor.replace(anchor,anchor+'\n    owned_boundary(); /* Before ordinary/software fallback can overtake owned work. */')
anchor='static int try_program_backend(void) {';assert executor.count(anchor)==1
executor=executor.replace(anchor,anchor+'\n    owned_boundary(); /* Before program inputs or target aliases are consumed. */')
for anchor in ['void nv2a_pb_exec_method(uint32_t subch, uint32_t method, uint32_t param)\n{']:
 assert executor.count(anchor)==1;executor=executor.replace(anchor,anchor+'\n    if(owned_state_cache_enabled && method<0x1700)owned_state_dirty=1;')
# Raw register writes and the reviewed matrix-span fast path also invalidate.
for anchor in ['    s_reg[(method & 0x1FFCu) / 4] = param;','        s_reg[m/4]=value;']:
 assert anchor in executor;condition='owned_state_cache_enabled && method<0x1700' if 'method &' in anchor else 'owned_state_cache_enabled'
 # Place invalidation AFTER the write: some original stores are the single
 # statement of an unbraced subchannel guard. Prepending would unguard them.
 executor=executor.replace(anchor,anchor+'\n    if('+condition+')owned_state_dirty=1;')
start=executor.index('    nv2a_fixed_state(constants,s_reg,');end=executor.index('    if(!inputs)inputs=malloc(21844u*sizeof *inputs);',start)
original=executor[start:end]
candidate='''    if(!owned_state_cache_enabled){
'''+original+'''    }else{
        static float state_cache[NV2A_FIXED_CONSTANTS][4],last_composite[16],last_offset[4],last_aa[2];
        static int state_valid,last_flip=-1;int flip=ffp_flip_normals();const float *offset=nv2a_vsh_constant(59);
        if(owned_state_dirty||memcmp(last_composite,s_gpu.composite,64)||memcmp(last_offset,offset,16)||last_aa[0]!=s_gpu.aa_sx||last_aa[1]!=s_gpu.aa_sy||last_flip!=flip){
            ++owned_state_builds;nv2a_fixed_state(state_cache,s_reg,s_gpu.composite,offset,s_gpu.aa_sx,s_gpu.aa_sy,flip);state_valid=1;
            for(unsigned row=0;row<NV2A_FIXED_CONSTANTS;++row)if(row!=6)for(unsigned k=0;k<4;++k)if(!isfinite(state_cache[row][k]))state_valid=0;
            memcpy(last_composite,s_gpu.composite,64);memcpy(last_offset,offset,16);last_aa[0]=s_gpu.aa_sx;last_aa[1]=s_gpu.aa_sy;last_flip=flip;owned_state_dirty=0;
        }else ++owned_state_hits;
        {static int verify=-1;if(verify<0)verify=getenv("PUNISHER_FIXED_STATE_CACHE_TEST")!=NULL;
         if(verify){float reference[NV2A_FIXED_CONSTANTS][4];nv2a_fixed_state(reference,s_reg,s_gpu.composite,offset,s_gpu.aa_sx,s_gpu.aa_sy,flip);
          if(memcmp(reference,state_cache,sizeof reference)){fprintf(stderr,"fixed shared-state exact mismatch\\n");exit(92);}}}
        if(!state_valid)return 0;memcpy(constants,state_cache,sizeof state_cache);
    }
'''
executor=executor[:start]+candidate+executor[end:];(out/'nv2a_pb_exec.c').write_text(executor)
s=(old/'submission_bridge.c').read_text();anchor='static unsigned fixed_calls,fixed_accepted;';assert s.count(anchor)==1
s=s.replace(anchor,'#include "owned.h"\n'+anchor)
s=s.replace('void fixed_submission_bind(void){','void fixed_submission_bind(void){if(getenv("PUNISHER_FIXED_STATE_CACHE_TEST")){owned_state_cache_enabled=1;owned_state_dirty=1;}')
s=s.replace('int result=renderer_fixed(s,b,&changed);','int result=(owned_enabled==1||owned_enabled==2)?owned_submit(s,b,&changed):renderer_fixed(s,b,&changed);')
for anchor in ['void fixed_submission_clear(void){','const void *fixed_submission_pixels(void){','void fixed_submission_drain(void){','void fixed_submission_select(int enabled,int reject){']:
 assert s.count(anchor)==1;s=s.replace(anchor,anchor+'owned_flush();')
s+='\n'+(tool/'boundaries.c.inc').read_text();(out/'bridge.c').write_text(s)
s=(old/'strip_benchmark.h').read_text();s='extern "C" void fixed_owned_enable(int);\nextern "C" unsigned fixed_owned_groups(void);\n'+s
s=s.replace('variant<4','variant<7').replace('order<4','order<7').replace('(order+round)%4','(order+round)%7')
s=s.replace('fixed_submission_select(variant>=2,0);','fixed_owned_enable(variant>=4?variant-3:0);fixed_submission_select(variant>=2,0);')
s=s.replace('variant==3?0:256','variant>=3?0:256').replace('variant==3?strips:','variant>=3?strips:')
s=s.replace('if(!visible||different||','if((variant==4||variant==5)&&fixed_owned_groups()!=groups.size())return 1;\n  if(!visible||different||')
s=s.replace('Immutable synthetic inputs with historical run lengths; excludes deferred ownership cost, no game FPS claim.','Synthetic inputs/historical lengths; variant4 owns prepared inputs and state. Textured/alias production boundaries excluded; no FPS claim.')
s='extern "C" void fixed_owned_state_report(unsigned);\n'+s
s=s.replace('if((variant==4||variant==5)&&fixed_owned_groups()!=groups.size())','fixed_owned_state_report(variant);\n  if((variant==4||variant==5)&&fixed_owned_groups()!=groups.size())')
(out/'strip_benchmark.h').write_text(s)
s=(old/'submission.cpp').read_text();s='extern "C" int fixed_owned_contract(void);\n'+s
s='extern "C" int fixed_owned_register_guard(void);\n'+s
s='extern "C" int fixed_owned_boundary_case(int,unsigned,unsigned*);\n'+s
s=s.replace('bool bench=argc==2', 'bool boundary_test=argc==2&&!std::strcmp(argv[1],"--owned-boundaries");\n bool bench=argc==2')
s=s.replace('!broken&&!strips)return 2','!broken&&!strips&&!boundary_test)return 2')
s=s.replace('fixed_submission_corrupt(broken);','fixed_submission_corrupt(broken);if(fixed_owned_contract()||fixed_owned_register_guard())return 1;')
s=s.replace('if(strips){int result=', '''if(boundary_test){unsigned failures=0;uint32_t images[2][4096];
  for(unsigned scenario=0;scenario<8;++scenario){for(int path=0;path<2;++path)failures+=fixed_owned_boundary_case(path,scenario,images[path]);
   unsigned different=0;for(unsigned i=0;i<4096;++i)different+=images[0][i]!=images[1][i];failures+=different!=0;
   std::printf("owned boundary scenario=%u different=%u failures=%u\\n",scenario,different,failures);}
  probe_renderer_shutdown();return failures?1:0;}
 if(strips){int result=''')
(out/'submission.cpp').write_text(s);(out/'owned.h').write_bytes((tool/'owned.h').read_bytes())
(out/'source_receipt.json').write_text(json.dumps({str(p.relative_to(root)):hashlib.sha256(p.read_bytes()).hexdigest() for p in [old/'submission_bridge.c',old/'submission.cpp',old/'strip_benchmark.h',old/'oracle.c',root/'src/renderer/d3d11_renderer.cpp',root/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c',tool/'owned.h']},indent=2))
