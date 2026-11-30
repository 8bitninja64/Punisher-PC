"""Draw-local decoder preparation experiment; never patches the runtime."""
from pathlib import Path
import argparse,hashlib,json,re,sys
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools/attribute_fetch_probe'))
from prepare import function
p=argparse.ArgumentParser();p.add_argument('output',type=Path);a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
sdk=ROOT/'external/xboxrecomp';source=(sdk/'src/kernel/nv2a_pb_exec.c').read_text()
constants='\n'.join(re.findall(r'^#define XBOX_CONTIG_(?:BASE|SIZE)\s+[^\r\n]+',(sdk/'src/kernel/kernel.h').read_text(),re.M));assert len(constants.splitlines())==2
code='/* xboxrecomp MIT extracts; see LICENSE.xboxrecomp. */\n'+constants+'\n'+re.search(r'typedef struct \{[^{}]+\} VertexAttr;',source).group()+'\n'
for name in ('static int guest_span_ok(','static uint32_t attr_elem_bytes('):code+=function(source,name)
ref=function(source,'static int fetch_attr(').replace('static int fetch_attr(','static __declspec(noinline) int reference_fetch(');code+=ref
code+='''
static __declspec(noinline) unsigned reference_batch(const VertexAttr*a,const uint32_t*indices,unsigned count,float (*out)[4],unsigned char*status){
 unsigned sum=0;for(unsigned j=0;j<count;++j){status[j]=(unsigned char)reference_fetch(a,indices[j],out[j]);sum+=status[j];}return sum;
}
static __declspec(noinline) unsigned candidate_batch(const VertexAttr*a,const uint32_t*indices,unsigned count,float (*out)[4],unsigned char*status){
 if(a->type!=2 || !a->size || !a->stride)return reference_batch(a,indices,count,out,status);
 const uint8_t*mem=(const uint8_t*)xbox_GetMemoryOffset();
 const unsigned n=a->size<4?a->size:4, bytes=attr_elem_bytes(a), inlined=s_gpu.inline_active;
 unsigned sum=0;
 switch(n){
'''
for n in range(1,5):
 code+=f'case {n}:\n for(unsigned j=0;j<count;++j){{\n'
 code+='''  const uint8_t*p;uint64_t at=(uint64_t)a->offset+(uint64_t)indices[j]*a->stride;
  out[j][0]=out[j][1]=out[j][2]=0.0f;out[j][3]=1.0f;status[j]=0;
  if(inlined){if(at+4>(size_t)s_gpu.inline_count*4)continue;p=(const uint8_t*)s_gpu.inline_buf+(size_t)at;}
  else {if(!a->offset||!guest_span_ok(at,bytes))continue;p=mem+at;}
'''
 for lane in range(n):code+=f'  memcpy(&out[j][{lane}],p+{lane*4},4);\n'
 code+='  status[j]=1;++sum;\n }break;\n'
code+=''' }return sum;
}
static int candidate_fetch(const VertexAttr*a,uint32_t index,float*out){unsigned char ok;candidate_batch(a,&index,1,(float(*)[4])out,&ok);return ok;}
'''
main=(ROOT/'tools/attribute_fetch_probe/main.c').read_text()
start=main.index('typedef int(*Fetch)');end=main.index('int main(void)',start)
main=main[:start]+'''typedef unsigned(*Fetch)(const VertexAttr*,const uint32_t*,unsigned,float(*)[4],unsigned char*);
static float outputs[64][4];static unsigned char status[64];static uint32_t indices[64];
static void measure(const char*label,Fetch fetch,unsigned mode,unsigned round,VertexAttr a,unsigned inlined){
 LARGE_INTEGER f,b,e;QueryPerformanceFrequency(&f);s_gpu.inline_active=inlined;s_gpu.inline_count=2048;
 for(unsigned j=0;j<64;++j)indices[j]=j;
 uint64_t successes=0;unsigned batches=65536;
 for(unsigned j=0;j<256;++j)fetch(&a,indices,64,outputs,status);
 QueryPerformanceCounter(&b);for(unsigned j=0;j<batches;++j)successes+=fetch(&a,indices,64,outputs,status);QueryPerformanceCounter(&e);
 printf("{\\"workload\\":\\"%s\\",\\"candidate\\":%u,\\"round\\":%u,\\"calls\\":%u,\\"ms\\":%.6f,\\"successes\\":%llu,\\"digest\\":\\"%016llx\\"}\\n",label,mode,round,batches*64,(e.QuadPart-b.QuadPart)*1000.0/f.QuadPart,(unsigned long long)successes,(unsigned long long)hash(outputs,sizeof outputs));
}
static void batch_controls(void){
 for(unsigned inline_mode=0;inline_mode<2;++inline_mode)for(unsigned type=0;type<16;++type)for(unsigned size=0;size<16;++size){
  VertexAttr a={inline_mode?0:4096,type,size,16};float ref[64][4],cand[64][4];unsigned char sr[64],sc[64];uint32_t ix[64];
  s_gpu.inline_active=inline_mode;s_gpu.inline_count=128;
  for(unsigned j=0;j<64;++j)ix[j]=j%7==0?UINT32_MAX:(j*17)%64;
  unsigned r=reference_batch(&a,ix,64,ref,sr),c=candidate_batch(&a,ix,64,cand,sc);
  CHECK(r==c);CHECK(!memcmp(ref,cand,sizeof ref));CHECK(!memcmp(sr,sc,sizeof sr));
 }s_gpu.inline_active=0;
}
'''+main[end:]
main=main.replace('    printf("{\\"checks', '    batch_controls();\n    printf("{\\"checks')
main=main.replace('mode?candidate_fetch:reference_fetch','mode?candidate_batch:reference_batch')
main=main.replace('static float outputs[64][4];','static unsigned batch_width=64;static float outputs[64][4];')
main=main.replace('unsigned batches=65536;', 'unsigned batches=4194304/batch_width;')
main=main.replace('fetch(&a,indices,64,outputs,status)', 'fetch(&a,indices,batch_width,outputs,status)')
main=main.replace('batches*64,','batches*batch_width,').replace('hash(outputs,sizeof outputs)','hash(outputs,batch_width*sizeof outputs[0])')
main=main.replace('    for(unsigned k=0;k<sizeof work/', '    const unsigned widths[]={3,6,16,64};\n    for(unsigned width_i=0;width_i<4;++width_i)for(unsigned k=0;k<sizeof work/')
main=main.replace('        measure(work[k].name,', '        batch_width=widths[width_i];char label[80];snprintf(label,sizeof label,"%s_batch%u",work[k].name,batch_width);\n        measure(label,')
(a.output/'functions.h').write_text(code);(a.output/'main.c').write_text(main);(a.output/'LICENSE.xboxrecomp').write_bytes((sdk/'LICENSE').read_bytes())
receipt={'source_sha256':hashlib.sha256(source.encode()).hexdigest(),'functions_sha256':hashlib.sha256(code.encode()).hexdigest(),'main_sha256':hashlib.sha256(main.encode()).hexdigest(),'scope':'3/6/16/64-element draw-local float decoder setup; all original per-element bounds and values retained; non-float reference fallback. Not a full executor or game benchmark.'}
(a.output/'receipt.json').write_text(json.dumps(receipt,indent=2))
