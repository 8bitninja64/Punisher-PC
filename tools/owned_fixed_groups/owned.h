/* Isolated untextured fixed-input batching experiment; never a runtime hook. */
static int owned_enabled;
static float owned_inputs[8192][9][4],owned_constants[NV2A_FIXED_CONSTANTS][4];
static uint32_t owned_indices[65532];
static Nv2aSurface owned_surface;static Nv2aRenderState owned_state;static Nv2aBatch owned_batch;static Nv2aFixedBatch owned_fixed;
static unsigned owned_vertices,owned_count,owned_groups;
extern void fixed_renderer_append(int);
extern unsigned long long fixed_renderer_append_hits(void);
static void owned_boundary(void){
 static int broken=-1;if(broken<0)broken=getenv("PUNISHER_OWNED_SKIP_BOUNDARY")!=NULL;
 if(!broken)owned_flush();
}
static void owned_flush(void){
 if(!owned_count)return;
 owned_fixed.inputs=(const float (*)[9][4])owned_inputs;owned_fixed.constants=(const float (*)[4])owned_constants;
 owned_fixed.indices=owned_indices;owned_fixed.vertex_count=owned_vertices;owned_fixed.count=owned_count;owned_batch.state=&owned_state;
 if(!renderer_fixed(&owned_surface,&owned_batch,&owned_fixed)){fprintf(stderr,"owned fixture renderer rejected delayed batch\n");exit(91);}
 ++owned_groups;owned_count=owned_vertices=0;
}
void fixed_owned_enable(int enabled){owned_flush();fixed_renderer_append(enabled==3);owned_enabled=enabled;owned_state_cache_enabled=enabled>=2;owned_state_dirty=1;owned_groups=0;owned_state_builds=owned_state_hits=0;}
void fixed_owned_state_report(unsigned variant){printf("owned state variant=%u builds=%u hits=%u groups=%u renderer_appends=%llu\n",variant,owned_state_builds,owned_state_hits,owned_groups,fixed_renderer_append_hits());}
unsigned fixed_owned_groups(void){return owned_groups;}
static int owned_submit(const Nv2aSurface *s,const Nv2aBatch *b,const Nv2aFixedBatch *r){
 /* Resource mutation/alias ownership is deliberately outside this fixture.
  * Decline textures/combiners rather than claim their state alone is sufficient. */
 int unsupported=b->combiner||b->texture||b->count||!b->state||!r->indices||!r->vertex_count||r->vertex_count>8192||r->count>65532;
 if(b->textures)for(unsigned i=0;i<4;++i)unsupported|=b->textures[i].valid!=0;
 if(unsupported){owned_flush();return 0;}
 if(owned_count&&(memcmp(&owned_surface,s,sizeof *s)||memcmp(&owned_state,b->state,sizeof owned_state)||
   memcmp(owned_constants,r->constants,sizeof owned_constants)||memcmp(owned_fixed.scale,r->scale,16)||memcmp(owned_fixed.legacy,r->legacy,16)||
   owned_batch.clip_plane_mode!=b->clip_plane_mode||owned_batch.fog_color!=b->fog_color||
   r->vertex_count>8192-owned_vertices||r->count>65532-owned_count))owned_flush();
 if(!owned_count){owned_surface=*s;owned_state=*b->state;owned_batch=*b;owned_batch.vertices=NULL;owned_batch.textures=NULL;owned_batch.texture=NULL;owned_batch.combiner=NULL;
  owned_fixed=*r;memcpy(owned_constants,r->constants,sizeof owned_constants);}
 memcpy(owned_inputs+owned_vertices,r->inputs,(size_t)r->vertex_count*sizeof owned_inputs[0]);
 for(unsigned i=0;i<r->count;++i){if(r->indices[i]>=r->vertex_count){fprintf(stderr,"owned fixture invalid index\n");exit(91);}owned_indices[owned_count+i]=owned_vertices+r->indices[i];}
 owned_vertices+=r->vertex_count;owned_count+=r->count;return 1;
}
int fixed_owned_contract(void){
 Nv2aSurface surface={0};Nv2aRenderState state={0};Nv2aBatch batch={0};Nv2aFixedBatch raw={0};
 float inputs[3][9][4]={0},constants[NV2A_FIXED_CONSTANTS][4]={0};uint32_t indices[3]={0,1,2};
 batch.state=&state;raw.inputs=(const float (*)[9][4])inputs;raw.constants=(const float (*)[4])constants;raw.indices=indices;raw.count=raw.vertex_count=3;
 inputs[0][0][0]=7;constants[0][0]=11;state.depth_func=0x207;
 if(owned_count||!owned_submit(&surface,&batch,&raw))return 1;
 inputs[0][0][0]=19;constants[0][0]=23;indices[0]=2;state.depth_func=0x201;
 int failed=owned_inputs[0][0][0]!=7||owned_constants[0][0]!=11||owned_indices[0]!=0||owned_state.depth_func!=0x207;
 /* This ownership-only sentinel is deliberately not submitted to the GPU. */
 owned_count=owned_vertices=0;
 Nv2aTexture textures[4]={0};textures[0].valid=1;batch.textures=textures;
 if(owned_submit(&surface,&batch,&raw)||owned_count)failed=1;
 printf("owned contract source mutation and textured fallback: %s\n",failed?"FAIL":"pass");return failed;
}
