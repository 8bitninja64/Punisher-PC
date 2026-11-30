#define main upstream_backend_main
#include "nv2a_ffp_backend_test.c"
#undef main
static unsigned observations,mismatches;
void probe_value(unsigned count,unsigned v,unsigned attr,int xok,int yok,const float *x,const float *y){
 ++observations;if(count!=3||!xok||!yok||memcmp(x,y,4*sizeof(float)))++mismatches;
}
int main(void){
 if(upstream_backend_main())return 2;
 unsigned failures=0,output_failures=0;
 const unsigned types[]={2,1,5,6};
 const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
 m(0x1e94,0);m(0x1e98,0);m(0x0328,0);m(0x0314,1);m(0x03bc,1);m(0x0298,0);
 for(unsigned k=0;k<16;++k){mf(0x0480+4*k,identity[k]);mf(0x0680+4*k,identity[k]);}
 mf(0x100c,.5f);mf(0x1010,.25f);mf(0x1014,.125f);mf(0x1034,0);mf(0x1038,0);mf(0x103c,1);
 for(unsigned t=0;t<4;++t){
  unsigned type=types[t],nsize=type==1||type==5?4:3,nbytes=type==2?12:type==6?4:8;
  for(unsigned a=0;a<16;++a)m(0x1760+4*a,0);
  m(0x1720,0x2000);m(0x1760,2|(3<<4)|(12<<8));
  m(0x1728,0x4000);m(0x1768,type|(nsize<<4)|(nbytes<<8));
  m(0x172c,0x3000);m(0x176c,0|(4<<4)|(4<<8));
  for(unsigned v=0;v<3;++v){
   putf(0x2000+12*v,v==1?4:1);putf(0x2004+12*v,v==2?4:1);putf(0x2008+12*v,0);
   memset(s_mem+0x4000+nbytes*v,0,nbytes);
   if(type==2)putf(0x4008+nbytes*v,1);
   else if(type==6)put32(0x4000+nbytes*v,511u<<22);
   else {int16_t z=type==1?32767:1;memcpy(s_mem+0x4004+nbytes*v,&z,2);}
   put32(0x3000+4*v,0xff804020);
  }
  unsigned before=s_be.draws;m(0x17fc,5);m(0x1810,2u<<24);m(0x17fc,0);
  if(s_be.draws!=before+1||s_be.count!=3)return 3;
  Nv2aVertex expected[3];memcpy(expected,s_be.v,sizeof expected);
  observations=mismatches=0;before=s_be.draws;m(0x17fc,5);
  for(unsigned v=0;v<3;++v){
   for(unsigned k=0;k<3;++k){uint32_t word;memcpy(&word,s_mem+0x2000+12*v+4*k,4);m(0x1818,word);}
   for(unsigned k=0;k<nbytes/4;++k){uint32_t word;memcpy(&word,s_mem+0x4000+nbytes*v+4*k,4);m(0x1818,word);}
   m(0x1818,0xff804020);
  }
  m(0x17fc,0);
  int output_ok=s_be.draws==before+1&&s_be.count==3;
  for(unsigned v=0;v<3&&output_ok;++v){
   const Nv2aVertex *x=&expected[v],*y=&s_be.v[v];
   if(x->x!=y->x||x->y!=y->y||x->z!=y->z||x->rhw!=y->rhw)output_ok=0;
   for(unsigned k=0;k<4;++k)if(x->color0[k]!=y->color0[k])output_ok=0;
  }
  if(!output_ok)++output_failures;
  printf("transformed output type=%u equivalent=%d\n",type,output_ok);
  int ok=observations==9&&!mismatches;
  printf("inline type=%u observations=%u mismatches=%u equivalent=%d\n",type,observations,mismatches,ok);if(!ok)++failures;
 }
 unsigned mixed_failures=0;
 for(unsigned bytes=1;bytes<=4;++bytes)for(unsigned shorts=1;shorts<=4;++shorts)for(unsigned tail=1;tail<=4;++tail){
  const unsigned ids[]={0,1,2,3,9};
  const unsigned types2[]={2,4,5,0,4},sizes[]={3,bytes,shorts,4,tail};
  const unsigned lens[]={12,bytes,2*shorts,4,tail},align[]={4,1,2,4,1};
  unsigned offsets[5],stride=0;
  unsigned char payload[512];memset(payload,0xcc,sizeof payload);
  for(unsigned a=0;a<16;++a)m(0x1760+4*a,0);
  for(unsigned a=0;a<5;++a){
   stride=(stride+align[a]-1)&~(align[a]-1);offsets[a]=stride;stride+=lens[a];
   unsigned address=0x2000+a*0x100;
   m(0x1720+ids[a]*4,address);m(0x1760+ids[a]*4,types2[a]|(sizes[a]<<4)|(lens[a]<<8));
   for(unsigned v=0;v<3;++v){
    for(unsigned k=0;k<lens[a];++k)s_mem[address+v*lens[a]+k]=(unsigned char)(7+v*19+a*11+k);
    if(a==0){putf(address+v*12,v==1?4:1);putf(address+v*12+4,v==2?4:1);putf(address+v*12+8,0);}
   }
  }
  for(unsigned v=0;v<3;++v)for(unsigned a=0;a<5;++a)
   memcpy(payload+v*stride+offsets[a],s_mem+0x2000+a*0x100+v*lens[a],lens[a]);
  observations=mismatches=0;m(0x17fc,5);
  for(unsigned at=0;at<(stride*3+3)/4;++at){uint32_t word;memcpy(&word,payload+at*4,4);m(0x1818,word);}
  m(0x17fc,0);
  int ok=observations==15&&!mismatches;
  if(!ok)++mixed_failures;
  printf("mixed byte=%u short=%u tail=%u stride=%u observations=%u mismatches=%u equivalent=%d\n",bytes,shorts,tail,stride,observations,mismatches,ok);
 }
 printf("mixed failures=%u/64\n",mixed_failures);failures+=mixed_failures;
 printf("layout failures=%u output failures=%u\n",failures,output_failures);return failures||output_failures?1:0;
}
