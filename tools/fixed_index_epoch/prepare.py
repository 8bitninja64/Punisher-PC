"""Fixed-only bookkeeping trial on copies of the integrated fixture/runtime."""
from pathlib import Path
import subprocess, sys, json, hashlib
root = Path(__file__).resolve().parents[2]
tool = Path(__file__).parent
out = Path(sys.argv[1])
subprocess.run([sys.executable, str(root/'tools/indexed_fixed_state/prepare_integrated.py'), str(out)], check=True)
def once(s, old, new):
    assert s.count(old) == 1, old
    return s.replace(old, new)
p = out/'nv2a_pb_exec.c'
s = p.read_text()
if 'static int fixed_epoch_mode=-1;' in s:
    s=once(s,'static int fixed_epoch_mode=-1;','static int fixed_epoch_mode;\nstatic unsigned fixed_epoch_wraps;')
    begin=s.index('    if(fixed_epoch_mode<0){const char *option=getenv("PUNISHER_FIXED_INDEX_EPOCH");')
    end=s.index('    static float (*inputs)[9][4];',begin)
    s=s[:begin]+s[end:]
    s=once(s,'    if(fixed_epoch_mode){\n        if(++epoch==0)', '    if(fixed_epoch_mode){\n        if(fixed_epoch_mode==2)epoch=UINT32_MAX; /* Fixture-only forced wrap. */\n        if(++epoch==0)')
    s=once(s,'memset(tags,0,sizeof tags);epoch=1;','memset(tags,0,sizeof tags);epoch=1;++fixed_epoch_wraps;')
else:
    start = s.index('static int try_fixed_backend(void) {')
    end = s.index('static int try_program_backend(void)', start)
    b = s[start:end]
    b = once(b, '    uint32_t cache_index[4096],cache_slot[4096],vertices=0,count=0,n=s_gpu.idx_count;', '''    uint32_t local_index[4096],local_slot[4096],vertices=0,count=0,n=s_gpu.idx_count;
        static uint32_t saved_index[4096],saved_slot[4096],tags[4096],epoch;
        uint32_t *cache_index=fixed_epoch_mode?saved_index:local_index;
        uint32_t *cache_slot=fixed_epoch_mode?saved_slot:local_slot;''')
    b = once(b, '    memset(cache_slot,0xFF,sizeof cache_slot);', '''    if(fixed_epoch_mode){
            if(fixed_epoch_mode==2)epoch=UINT32_MAX; /* Fixture-only forced wrap. */
            if(++epoch==0){memset(tags,0,sizeof tags);epoch=1;++fixed_epoch_wraps;}
        }else memset(cache_slot,0xFF,sizeof local_slot);''')
    b = once(b, 'cache_slot[hash]!=UINT32_MAX && cache_index[hash]==index', '(fixed_epoch_mode?tags[hash]==epoch:cache_slot[hash]!=UINT32_MAX) && cache_index[hash]==index')
    b = once(b, '        cache_index[hash]=index;', '        if(fixed_epoch_mode)tags[hash]=epoch;\n        cache_index[hash]=index;')
    s = s[:start]+'static int fixed_epoch_mode;\nstatic unsigned fixed_epoch_wraps;\n'+b+s[end:]
p.write_text(s)
p = out/'bridge.c';p.write_text(p.read_text()+'\n'+(tool/'checks.c.inc').read_text())
p = out/'submission.cpp';s = p.read_text()
s = once(s, '#include "strip_benchmark.h"', '#include "strip_benchmark.h"\n'+(tool/'driver.cpp.inc').read_text())
s = once(s, 'bool indexed_test=argc==2', 'bool epoch_check=argc==2&&!std::strcmp(argv[1],"--epoch-check"),epoch_bench=argc==2&&!std::strcmp(argv[1],"--epoch-bench");\n bool indexed_test=argc==2')
s = once(s, '!strips&&!indexed_test)return 2', '!strips&&!indexed_test&&!epoch_check&&!epoch_bench)return 2')
s = once(s, 'if(fixed_owned_register_guard())return 1;', 'fixed_epoch_select(std::getenv("PUNISHER_FIXED_INDEX_MODE")?1:0);\n if(epoch_check||epoch_bench){int result=epoch_check?fixed_epoch_checks():epoch_benchmark();probe_renderer_shutdown();return result;}\n if(fixed_owned_register_guard())return 1;')
p.write_text(s)
(out/'epoch_receipt.json').write_text(json.dumps({p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in [out/'nv2a_pb_exec.c',out/'bridge.c',out/'submission.cpp',Path(__file__)]},indent=2))
