from pathlib import Path
import hashlib,json,difflib,sys,subprocess
root=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
s=(root/'external/xboxrecomp/src/kernel/kernel_hal.c').read_text()
base=subprocess.check_output(['git','-C',str(root/'external/xboxrecomp'),'show','HEAD:src/kernel/kernel_hal.c'],text=True)
a=base.index('uint64_t xbox_ReadTimeStampCounter(void)');b=base.index('\n}\n',a)+3
old=base[a:b]
new='''static LARGE_INTEGER s_tsc_frequency, s_tsc_origin;
static INIT_ONCE s_tsc_once = INIT_ONCE_STATIC_INIT;
static BOOL CALLBACK initialize_tsc(PINIT_ONCE once, PVOID parameter, PVOID *context)
{
    (void)once; (void)parameter; (void)context;
    QueryPerformanceFrequency(&s_tsc_frequency);
    QueryPerformanceCounter(&s_tsc_origin);
    if (!s_tsc_frequency.QuadPart) s_tsc_frequency.QuadPart = 1;
    return TRUE;
}
uint64_t xbox_ReadTimeStampCounter(void)
{
    LARGE_INTEGER now;
    InitOnceExecuteOnce(&s_tsc_once, initialize_tsc, NULL, NULL);
    QueryPerformanceCounter(&now);
    uint64_t ticks = (uint64_t)(now.QuadPart - s_tsc_origin.QuadPart);
    uint64_t secs = ticks / (uint64_t)s_tsc_frequency.QuadPart;
    uint64_t rem = ticks % (uint64_t)s_tsc_frequency.QuadPart;
    return secs * XBOX_TSC_HZ + (rem * XBOX_TSC_HZ) / (uint64_t)s_tsc_frequency.QuadPart;
}
'''
actual_hash=hashlib.sha256(s.encode()).hexdigest()
if old not in s:
 assert new in s, 'Unreviewed counter implementation'
 s=s.replace(new,old)
for name,text in [('baseline',old),('candidate',new)]:
 (out/(name+'.h')).write_text('#define XBOX_TSC_HZ 733333333ull\n'+text)
(out/'candidate.patch').write_text(''.join(difflib.unified_diff(s.splitlines(True),s.replace(old,new).splitlines(True),fromfile='a/src/kernel/kernel_hal.c',tofile='b/src/kernel/kernel_hal.c')))
(out/'receipt.json').write_text(json.dumps(dict(actual_source_sha256=actual_hash,source_sha256=hashlib.sha256(s.encode()).hexdigest(),baseline_sha256=hashlib.sha256(old.encode()).hexdigest(),candidate_sha256=hashlib.sha256(new.encode()).hexdigest()),indent=2))
(out/'LICENSE.xboxrecomp').write_bytes((root/'external/xboxrecomp/LICENSE').read_bytes())
