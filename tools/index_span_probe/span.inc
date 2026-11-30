/* Isolated candidate: non-incrementing index words have no callbacks or fences.
 * Read every supplied word in order; retain first-word initialization/dispatch. */
unsigned probe_index_span(unsigned sub,unsigned method,const uint32_t *words,unsigned n){
 if(sub||!words||n<4||n>2047||(method!=0x1800&&method!=0x1808)||s_ftrace||gpu_verbose())return 0;
 nv2a_pb_exec_method(0,method,words[0]);
 const volatile uint32_t *input=words;
 for(unsigned i=1;i<n;++i){uint32_t value=input[i];s_reg[method/4]=value;
  if(method==0x1800){if(s_gpu.prim&&s_gpu.idx_count+2<=NV_MAX_INDICES){s_gpu.idx[s_gpu.idx_count++]=(uint16_t)value;s_gpu.idx[s_gpu.idx_count++]=(uint16_t)(value>>16);}}
  else if(s_gpu.prim&&s_gpu.idx_count<NV_MAX_INDICES)s_gpu.idx[s_gpu.idx_count++]=value;
 }
 return n;
}
void probe_index_seed(unsigned prim,unsigned n){s_gpu.prim=prim;s_gpu.idx_count=n;for(unsigned i=0;i<NV_MAX_INDICES;++i)s_gpu.idx[i]=0xdead0000u+i;memset(s_reg,0,sizeof s_reg);}
void probe_index_reset(void){s_gpu.idx_count=0;}
unsigned probe_index_snapshot(uint32_t *out){memcpy(out,s_gpu.idx,sizeof s_gpu.idx);memcpy(out+NV_MAX_INDICES,s_reg,sizeof s_reg);return s_gpu.idx_count;}
void probe_index_trace(unsigned enabled){s_ftrace=enabled;}
