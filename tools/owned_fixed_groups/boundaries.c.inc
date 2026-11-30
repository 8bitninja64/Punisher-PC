/* Actual command paths and D3D output; copied fixture only. */
int fixed_owned_register_guard(void){
 fixed_submission_setup(5,0,3,17);
 unsigned failures=0;
 for(int enabled=0;enabled<2;++enabled){
  owned_state_cache_enabled=enabled;
  uint32_t prior=s_reg[0x0a10/4];
  nv2a_pb_exec_method(1,0x0a10,prior^0x12345678u);
  if(s_reg[0x0a10/4]!=prior){fprintf(stderr,"non-3D channel changed 3D register cache=%d\n",enabled);++failures;}
 }
 owned_state_cache_enabled=0;owned_state_dirty=1;
 return failures!=0;
}
int fixed_owned_boundary_case(int path,unsigned scenario,uint32_t *pixels){
 fixed_owned_enable(path?2:0);fixed_submission_select(1,0);fixed_submission_setup(5,0,3,17);
 fixed_submission_clear();fixed_submission_draw(3,3,5,0);
 unsigned failures=0;
 if(path&&owned_count!=3){fprintf(stderr,"boundary failed to queue first strip\n");++failures;}
 switch(scenario){
 case 0:nv2a_pb_exec_submit();break;
 case 1:nv2a_pb_exec_finish();break;
 case 2:mf(0x0a10,.75f);break;
 case 3:
  /* Rejection occurs before the owning callback; the CPU fallback must drain. */
  reject_fixed=1;fixed_submission_draw(3,3,5,0);reject_fixed=0;break;
 case 4:m(0x17c8,0);break;
 case 5:
  s_sem_va=0x90000;put32(s_sem_va,0);m(0x1d70,0x1234abcd);
  if(*(uint32_t*)(s_mem+0x90000)!=0x1234abcd)++failures;s_sem_va=0;break;
 case 6:{
  /* One rejected strip must not invalidate the pending valid strips. */
  float old[4];memcpy(old,s_gpu.composite+12,16);memset(s_gpu.composite+12,0,16);
  fixed_submission_draw(3,3,5,0);memcpy(s_gpu.composite+12,old,16);
  if(path&&owned_count!=3)++failures;
  fixed_submission_draw(3,3,5,0);if(path&&owned_count!=6)++failures;
  nv2a_pb_exec_finish();break;}
 case 7:
  for(unsigned i=0;i<2731;++i)fixed_submission_draw(3,3,5,0);
  if(path&&owned_groups<1)++failures;
  nv2a_pb_exec_finish();break;
 default:++failures;break;
 }
 if(path&&owned_count){fprintf(stderr,"pending group crossed boundary scenario=%u count=%u\n",scenario,owned_count);++failures;}
 memcpy(pixels,fixed_submission_pixels(),4096*4);
 return failures!=0;
}
