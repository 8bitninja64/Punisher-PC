"""Copy actual walker and private generated distance helper; no runtime edits."""
from pathlib import Path
import hashlib,json,sys
r=Path(__file__).resolve().parents[2];o=Path(sys.argv[1]);o.mkdir(parents=True,exist_ok=True)
walker=r/'external/xboxrecomp/src/kernel/nv2a_pb_scan.c'
guest=r/'private/generated/xboxrecomp/recomp_0107.c';text=guest.read_text()
start=text.index('void sub_00322A70(void)\n{');end=text.index('\n}\n',start)+3
helper=text[start:end]
assert 'RECOMP_ABI_CALL' not in helper and 'RECOMP_ICALL' not in helper
# Guard the original branch constants and patch sites used by the audit. The
# private helper is compiled verbatim; no translated title body enters Git.
wait=text[text.index('void sub_00322C90(void)\n{'):text.index('void sub_00322E00(void)\n{')]
for needle in ['(uint32_t)(0x2400)','(uint32_t)(0x2000)','MEM32(edi + 0x10) = 0x40110;','MEM32(edi + 0x18) = 0x40100;','MEM32(edi + 0x1C) = 5;']:
    assert needle in wait,needle
original=walker.read_text()
anchor='''    if (get_reg) {                            /* what the poll thread writes too */
        *get_reg = s_get;
        s_pub = s_get;
    }'''
if 'punisher_pfb_service_scope' in original:
    assert 'if(service_mode)' in original and 'InterlockedCompareExchange' in original
    candidate=original # Actual integrated off/on paths, selected per process.
else:
    assert original.count(anchor)==1
    candidate=original.replace(anchor,'''    if (get_reg) {
        uint32_t observed=(uint32_t)InterlockedCompareExchange((volatile LONG *)get_reg,(LONG)s_get,(LONG)s_pub);
        if(observed==s_pub)s_pub=s_get;
        else nv2a_pb_resync(observed); /* preserve an external reset during submit */
    }''')
(o/'walker_reference.inc').write_text(original);(o/'walker_candidate.inc').write_text(candidate);(o/'guest.inc').write_text(helper)
names=['00322A70','00322AA0','00322C20','00322C90']
bodies=[]
for name in names:
    a=text.index('void sub_'+name+'(void)\n{');b=text.index('\n}\n',a)+3
    bodies.append(text[a:b])
(o/'handshake.inc').write_text('\n'.join(bodies))
for mode in ['reference','candidate']:
    (o/f'upstream_{mode}.c').write_text('#include <windows.h>\n#include "walker_'+mode+'.inc"\n')
(o/'LICENSE.xboxrecomp').write_bytes((r/'external/xboxrecomp/LICENSE').read_bytes())
(o/'receipt.json').write_text(json.dumps({'sources':{str(p.relative_to(r)):hashlib.sha256(p.read_bytes()).hexdigest() for p in [walker,guest]},'guest_helper_sha256':hashlib.sha256(helper.encode()).hexdigest(),'scope':'Private actual generated distance helper plus actual walker with synthetic executor/guest actions. No original assets in tracked sources, no GPU completion or native safety proof.'},indent=2))
