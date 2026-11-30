#include "nv2a_vsh_interp.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
uint32_t nv2a_vsh_export(uint32_t [136][4],float [192][4]);
uint32_t probe_program_descriptor(const uint32_t **,float [192][4],uint32_t *);
static unsigned checks;
static void check(void){
 uint32_t reference[136][4],mask=0,observed_mask=0;float constants[192][4],observed[192][4];const uint32_t *p=0;
 uint32_t n=nv2a_vsh_export(reference,constants),m=probe_program_descriptor(&p,observed,&observed_mask);
 if(n!=m){puts("count mismatch");exit(1);}
 if(n){
  for(unsigned i=0;i<n;++i){const uint32_t *ins=reference[i];
   if(((ins[2]>>26)&3)==2||((ins[2]>>11)&3)==2||((ins[3]>>28)&3)==2)mask|=1u<<((ins[1]>>9)&15);}
  if(memcmp(reference,p,n*16)||memcmp(constants,observed,sizeof constants)||mask!=observed_mask){puts("descriptor mismatch");exit(1);}
 }
 ++checks;
}
int main(void){
 uint32_t rng=0x11223344;
 for(unsigned i=0;i<136;++i){uint32_t words[4]={0,0,0,i%13==0};nv2a_vsh_set_instruction(i,words);}
 for(unsigned i=0;i<5000;++i){
  rng=rng*1664525u+1013904223u;uint32_t words[4]={rng,rng^0x11223344,rng>>3,rng<<1};
  if(i%3==0)words[3]|=1;
  switch(i%7){
   case 0:nv2a_vsh_set_instruction(rng%140,words);break;
   case 1:nv2a_vsh_set_start_slot(rng%140);break;
   case 2:nv2a_vsh_set_load_slot(rng%140);for(unsigned w=0;w<4;++w){nv2a_vsh_program_word(words[w]);check();}break;
   case 3:nv2a_vsh_set_constant(rng%196,(const float*)words);break;
   case 4:nv2a_vsh_set_constant_load(rng%196);for(unsigned w=0;w<4;++w){nv2a_vsh_constant_word(words[w]);check();}break;
   case 5:nv2a_vsh_set_cxt_write(i&1);break;
   case 6:nv2a_vsh_set_start_slot(0);nv2a_vsh_set_cxt_write(0);break;
  }
  check();check();
 }
 nv2a_vsh_set_cxt_write(0);nv2a_vsh_set_start_slot(0);
 for(unsigned i=0;i<136;++i){uint32_t words[4]={0};nv2a_vsh_set_instruction(i,words);}check();
 {uint32_t words[4]={0,0,0,1};nv2a_vsh_set_instruction(135,words);}check();
 nv2a_vsh_set_start_slot(136);check();nv2a_vsh_set_start_slot(0xffffffffu);check();
 printf("PASS %u descriptor mutation/cold/warm comparisons\n",checks);return 0;
}
