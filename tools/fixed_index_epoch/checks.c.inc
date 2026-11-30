void fixed_epoch_select(int mode){nv2a_pb_exec_finish();fixed_epoch_mode=mode;}
static uint64_t epoch_digest;
static unsigned epoch_calls;
static void epoch_hash(const void *p,size_t n){const unsigned char *s=p;for(size_t i=0;i<n;++i)epoch_digest=(epoch_digest^s[i])*1099511628211ull;}
static int epoch_sink(const Nv2aSurface *s,const Nv2aBatch *b,const Nv2aFixedBatch *r){
 ++epoch_calls;epoch_hash(&r->vertex_count,sizeof r->vertex_count);epoch_hash(&r->count,sizeof r->count);
 epoch_hash(r->inputs,r->vertex_count*9*16);epoch_hash(r->indices,r->count*4);
 epoch_hash(r->constants,NV2A_FIXED_CONSTANTS*16);epoch_hash(r->scale,16);epoch_hash(r->legacy,16);
 epoch_hash(s,sizeof *s);epoch_hash(b->state,sizeof *b->state);return 1;
}
int fixed_epoch_checks(void){
 unsigned failures=0,cases=0;uint64_t corpus=0;
 const unsigned counts[]={3,6,32,4098,21844};
 int (*saved)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aFixedBatch*)=s_fixed_draw;
 for(unsigned skin=0;skin<7;++skin)for(unsigned topology=5;topology<=7;++topology)
 for(unsigned size=0;size<5;++size)for(unsigned pattern=0;pattern<3;++pattern)for(unsigned mutation=0;mutation<2;++mutation){
  uint64_t expected=0;unsigned expected_calls=0;int expected_result=0;
  for(unsigned path=0;path<3;++path){
   fixed_epoch_mode=path;fixed_state_cache_enabled=1;fixed_state_dirty=1;
   fixed_submission_setup(skin,1,3,17);
   const unsigned originals[]={0x2000,0x7000,0x4000,0x6000};
   for(unsigned a=0;a<4;++a){unsigned base=0x10000+a*0x20000;
    for(unsigned v=0;v<8192;++v)memcpy(s_mem+base+v*16,s_mem+originals[a]+(v%3)*16,16);
    m(0x1720+4*a,base);
   }
   if(mutation)putf(0x10000,2.25f);
   s_gpu.prim=topology;s_gpu.idx_count=counts[size];
   for(unsigned i=0;i<s_gpu.idx_count;++i)s_gpu.idx[i]=pattern==0?i%6:pattern==1?(i%3==1?4096:0):i%8192;
   s_fixed_draw=epoch_sink;s_fixed_min_vertices=0;epoch_calls=0;epoch_digest=14695981039346656037ull;
   int result=try_fixed_backend();
   if(!path){expected=epoch_digest;expected_calls=epoch_calls;expected_result=result;}
   else failures+=expected!=epoch_digest||expected_calls!=epoch_calls||expected_result!=result;
  }
  failures+=!expected_calls||!expected_result;++cases;corpus^=expected+cases;
 }
 failures+=fixed_epoch_wraps==0;s_fixed_draw=saved;s_gpu.idx_count=0;fixed_epoch_mode=0;
 printf("fixed epoch cases=%u forced_wraps=%u corpus=%016llx failures=%u\n",cases,fixed_epoch_wraps,(unsigned long long)corpus,failures);
 return failures?1:0;
}
