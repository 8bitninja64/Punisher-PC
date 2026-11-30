void indexed_state_sequence(unsigned mode,unsigned count,unsigned strips){
 fixed_submission_setup(mode,0,6,17);mf(0x680,2);mf(0x694,2);
 /* The retained native draw controls select three point lights (0x2a). */
 m(0x3bc,42);
 for(unsigned light=0;light<3;++light){unsigned b=0x1000+128*light;
  mf(b,.01f);mf(b+0xc,.2f);mf(b+0x10,.15f);mf(b+0x14,.1f);mf(b+0x24,100);
  mf(b+0x5c,2.0f+light);mf(b+0x60,3);mf(b+0x64,6);mf(b+0x68,1);mf(b+0x6c,.1f);mf(b+0x70,.05f);
 }
 for(unsigned i=0;i<count;++i){
  /* Four changing, actually used normal matrices, same pixel state/texture.
   * A grid makes multiple states visible simultaneously, not just the last. */
  for(unsigned slot=0;slot<4;++slot){
   mf(0x580+64*slot+8,.03125f*((i+slot)%13));
   mf(0x580+64*slot+24,.0625f*((i+2*slot)%11));
  }
  const float offset[4]={-4.0f+(i%8)*8.0f,-6.0f+((i/8)%8)*8.0f,0,0};
  nv2a_vsh_set_constant(59,offset);
  for(unsigned strip=0;strip<strips;++strip)fixed_submission_draw(6,6,6,0);
 }
}
