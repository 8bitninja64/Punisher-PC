"""Copy unchanged executor; compare compiler whole-program optimization only."""
from pathlib import Path
import hashlib
import json
import sys
root=Path(__file__).resolve().parents[2]
out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
source=root/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c'
executor=source.read_text().replace('#include "../d3d/d3d8_swizzle.h"',
    '#include "'+(root/'external/xboxrecomp/src/d3d/d3d8_swizzle.h').as_posix()+'"')
fixture=(root/'tests/test_compact_inputs.c').read_text()
fixture=fixture.replace('#include <windows.h>', '#include <windows.h>\n#include <bcrypt.h>')
anchor='static void compare(unsigned prim,unsigned n,unsigned unique){'
helper='''static BCRYPT_ALG_HANDLE digest_algorithm;
static BCRYPT_HASH_HANDLE corpus_hash;
static void digest_bytes(const void *p, size_t n){CHECK(BCryptHashData(corpus_hash,(PUCHAR)p,(ULONG)n,0)>=0);}
static void digest_snapshot(const Snapshot *s){
 digest_bytes(&s->count,12);digest_bytes(s->program,s->instructions*16);
 digest_bytes(s->indices,s->count*4);digest_bytes(s->constants,sizeof s->constants);
 digest_bytes(s->scale,sizeof s->scale);digest_bytes(s->legacy,sizeof s->legacy);
 digest_bytes(s->inputs,s->vertices*256);digest_bytes(&s->surface,sizeof s->surface);
 digest_bytes(&s->state,sizeof s->state);digest_bytes(s->textures,sizeof s->textures);
}
'''
assert fixture.count(anchor)==1
fixture=fixture.replace(anchor,helper+anchor)
fixture=fixture.replace('    checked_bytes+=sizeof reference;',
                        '    checked_bytes+=sizeof reference;digest_snapshot(&reference);')
anchor='    for(unsigned scenario=0;scenario<128;++scenario){'
assert fixture.count(anchor)==1
fixture=fixture.replace(anchor,'''    CHECK(BCryptOpenAlgorithmProvider(&digest_algorithm,BCRYPT_SHA256_ALGORITHM,NULL,0)>=0);
    CHECK(BCryptCreateHash(digest_algorithm,&corpus_hash,NULL,0,NULL,0,0)>=0);
'''+anchor)
anchor='    printf("compact input equivalence:'
assert fixture.count(anchor)==1
fixture=fixture.replace(anchor,'''    unsigned char digest[32];CHECK(BCryptFinishHash(corpus_hash,digest,32,0)>=0);
    printf("corpus_sha256=");for(unsigned i=0;i<32;++i)printf("%02x",digest[i]);puts("");
    BCryptDestroyHash(corpus_hash);BCryptCloseAlgorithmProvider(digest_algorithm,0);
'''+anchor)
# Keep the same workload sizes, owning sink and controls as the prior complete
# executor experiment. Only bound repetitions; no format distribution changes.
fixture=fixture.replace('iterations=size<2?200000:10000','iterations=size<2?20000:1000')
(out/'executor.c').write_text(executor)
(out/'fixture.c').write_text(fixture)
(out/'UPSTREAM_LICENSE').write_bytes((root/'external/xboxrecomp/LICENSE').read_bytes())
(out/'receipt.json').write_text(json.dumps({'executor_source_sha256':hashlib.sha256(source.read_bytes()).hexdigest(),
 'generated':{n:hashlib.sha256((out/n).read_bytes()).hexdigest() for n in ['executor.c','fixture.c']},
 'difference':'Same generated sources; candidate /GL and /LTCG, same /O2 /Ob2 /fp:precise'},indent=2))
