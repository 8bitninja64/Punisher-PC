// Project-authored fixed-function counterpart of the existing CPU executor.
// Position has been weighted on CPU; normal.w carries its exact projection w.
#ifdef PUNISHER_INDEXED_FIXED_STATE
cbuffer IndexedFixedState : register(b1) { float4 indexedState[4080]; };
#define FIXED_STATE(row) indexedState[stateBase+row]
#else
cbuffer FixedState : register(b1) { float4 fixedState[68]; };
#define FIXED_STATE(row) fixedState[row]
#endif
struct FixedInput {
 float4 pos:ATTR0;float4 weights:ATTR1;float4 normal:ATTR2;float4 color:ATTR3;
 float4 t0:ATTR4;float4 t1:ATTR5;float4 t2:ATTR6;float4 t3:ATTR7;float4 flags:ATTR8;
};
struct ResidentVertex {
 float4 pos:POSITION;float4 d0:COLOR0;float4 d1:COLOR1;
 float4 t0:TEXCOORD0;float4 t1:TEXCOORD1;float4 t2:TEXCOORD2;float4 t3:TEXCOORD3;
 float fogc:FOG; // fixed function: 0, as the executor's ffp_vertex
};
float fixed_dot3(float3 a,float3 b){precise float v=a.x*b.x+a.y*b.y;v=v+a.z*b.z;return v;}
float fixed_dot4(float4 a,float4 b){precise float v=a.x*b.x+a.y*b.y;v=v+a.z*b.z;v=v+a.w*b.w;return v;}
float4 fixed_clamp(float4 v){return float4(v.x<0?0:v.x>1?1:v.x,v.y<0?0:v.y>1?1:v.y,v.z<0?0:v.z>1?1:v.z,v.w<0?0:v.w>1?1:v.w);}
ResidentVertex fixed_transform(FixedInput i){
#ifdef PUNISHER_INDEXED_FIXED_STATE
 uint stateBase=asuint(i.flags.y)*68;
#endif
 ResidentVertex o=(ResidentVertex)0;
 uint4 control=asuint(FIXED_STATE(6));uint mode=control.x,flags=asuint(i.flags.x);
 precise float4 p=i.pos;precise float w=i.normal.w;
 precise float3 clip;
 [unroll]for(uint row=0;row<3;++row)clip[row]=fixed_dot4(FIXED_STATE(row),p);
 o.pos=float4((clip.xy/w+FIXED_STATE(4).xy)*FIXED_STATE(5).xy,clip.z/w+FIXED_STATE(4).z,w);
 bool have_color=(flags&8)!=0;
 precise float4 color=have_color?i.color:float4(1,1,1,1);
 if(control.y&&(flags&4)){
  precise float3 eye,n;
  if(mode>=1&&mode<=6){
   precise float4 value=0;precise float remaining=1;float4 normal=float4(i.normal.xyz,0);
   uint count=(mode+3)/2;
   [loop]for(uint slot=0;slot<count;++slot){
    precise float weight=i.weights[slot];if((mode&1)&&slot==count-1)weight=remaining;
    remaining=remaining-weight;precise float4 transformed;
    [unroll]for(uint row=0;row<4;++row)transformed[row]=fixed_dot4(FIXED_STATE(12+slot*4+row),normal);
    value=value+weight*transformed;
   }
   n=value.xyz;eye=p.xyz;
  }else{
   [unroll]for(uint row=0;row<3;++row){float4 m=FIXED_STATE(8+row);
    eye[row]=fixed_dot3(m.xyz,p.xyz)+m.w;n[row]=fixed_dot3(m.xyz,i.normal.xyz);}
  }
  precise float len=sqrt(fixed_dot3(n,n));if(len>1e-8)n=n/len;
  if(FIXED_STATE(5).z&&fixed_dot3(n,eye)>0)n=-n;
  color=float4(FIXED_STATE(7).xyz,0);
  [loop]for(uint light=0;light<8;++light){
   uint kind=(control.z>>(2*light))&3,slot=28+light*5;if(!kind)continue;
   precise float3 direction;precise float attenuation=1;
   if(kind==1)direction=FIXED_STATE(slot+2).xyz;
   else{
    direction=FIXED_STATE(slot+3).xyz-eye;precise float distance=sqrt(fixed_dot3(direction,direction));
    float range=FIXED_STATE(slot).w;if(distance>range&&range>0)continue;
    if(distance>1e-8)direction=direction/distance;
    float3 a=FIXED_STATE(slot+4).xyz;
    attenuation=a.x+a.y*distance+a.z*distance*distance;attenuation=attenuation>1e-8?1/attenuation:1;
   }
   precise float diffuse=fixed_dot3(n,direction);if(diffuse<0)diffuse=0;
   [unroll]for(uint k=0;k<3;++k){
    precise float ambient=FIXED_STATE(slot)[k],light_color=FIXED_STATE(slot+1)[k];
    if(have_color&&((control.w>>2)&3)==1)ambient=ambient*i.color[k];
    if(have_color&&((control.w>>4)&3)==1)light_color=light_color*i.color[k];
    color[k]=color[k]+attenuation*(ambient+light_color*diffuse);
   }
  }
  color.w=have_color&&((control.w>>4)&3)==1?i.color.w:FIXED_STATE(7).w;
 }
 o.d0=fixed_clamp(color);o.t0=i.t0;o.t1=i.t1;o.t2=i.t2;o.t3=i.t3;return o;
}
ResidentVertex main(FixedInput i){return fixed_transform(i);}
