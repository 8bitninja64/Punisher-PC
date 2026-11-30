// Project-authored counterpart of the CPU near-plane polygon clipper.
cbuffer ResidentState:register(b2) { float4 residentScale; float4 residentLegacy; float4 residentFog; };
struct ResidentVertex {
 float4 pos:POSITION; float4 d0:COLOR0; float4 d1:COLOR1;
 float4 t0:TEXCOORD0; float4 t1:TEXCOORD1; float4 t2:TEXCOORD2; float4 t3:TEXCOORD3;
 float fogc:FOG;
};
// The executor's fog unit (nv2a_pb_exec.c fog_factor), from the fog coordinate:
// oFog.x for a vertex program, 0 for fixed function. residentFog: enable,
// mode, SET_FOG_PARAMS 0 and 1. Disabled: factor 1.
float fog_factor(float d) {
 if(residentFog.x==0)return 1;
 uint mode=(uint)residentFog.y;precise float px=residentFog.z,py=residentFog.w;precise float f;
 if(mode==0x800||mode==0x802){precise float e=exp2(d*py*16.0);f=px+e;f=f-1.5;}
 else if(mode==0x801||mode==0x803){precise float e=exp2(-d*d*py*py*32.0);f=px+e;f=f-1.5;}
 else {precise float m=d*py;f=px+m;f=f-1.0;}
 if(mode==0x802||mode==0x803||mode==0x804)f=abs(f);
 if(isnan(f))f=1;
 return f<0?0:(f>1?1:f);
}
ResidentVertex interpolate(ResidentVertex a,ResidentVertex b,float t) {
 ResidentVertex o;
 o.pos=a.pos+(b.pos-a.pos)*t;o.d0=a.d0+(b.d0-a.d0)*t;o.d1=a.d1+(b.d1-a.d1)*t;
 o.t0=a.t0+(b.t0-a.t0)*t;o.t1=a.t1+(b.t1-a.t1)*t;
 o.t2=a.t2+(b.t2-a.t2)*t;o.t3=a.t3+(b.t3-a.t3)*t;o.fogc=a.fogc+(b.fogc-a.fogc)*t;return o;
}
float distance_to_plane(ResidentVertex v,uint plane) {
 return plane==0?v.pos.w-0.001:v.pos.z-residentScale.z*v.pos.w;
}
PixelIn project_screen(ResidentVertex v) {
 PixelIn o;
 float w=v.pos.w;
 float3 screen=v.pos.xyz;
 // Match the reference's divide then reciprocal reconstruction.
 float reconstructed=1.0/(1.0/w);
 o.position=float4((screen.x*2/viewport.x-1)*reconstructed,
                  (1-screen.y*2/viewport.y)*reconstructed,screen.z*viewport.z*reconstructed,reconstructed);
 o.color0=v.d0;o.color1=v.d1;o.tc0=v.t0;o.tc1=v.t1;o.tc2=v.t2;o.tc3=v.t3;
 o.fog=fog_factor(v.fogc);o.legacy=v.t0.xy*residentLegacy.xy;return o;
}
PixelIn project_vertex(ResidentVertex v) {v.pos.xyz/=v.pos.w;return project_screen(v);}
[maxvertexcount(9)]
void resident_geometry(triangle ResidentVertex input[3],inout TriangleStream<PixelIn> stream) {
 ResidentVertex polygon[8]=(ResidentVertex[8])0;
 ResidentVertex next[8]=(ResidentVertex[8])0;
 ResidentVertex screen[3]=(ResidentVertex[3])0;uint n=3;bool inside=true;
 [unroll] for(uint i=0;i<3;++i) {
   polygon[i]=input[i];
   // Positive zero has the screen-space convention; negative zero stays clipped.
   if(asuint(polygon[i].pos.w)==0)polygon[i].pos.w=1;
   polygon[i].pos.xy*=residentScale.xy;
   screen[i]=polygon[i];
   polygon[i].pos.xyz*=polygon[i].pos.w;
   if(!all(isfinite(polygon[i].pos)))return;
   if(residentScale.w!=0&&!isfinite(distance_to_plane(polygon[i],1)))return;
   if(distance_to_plane(polygon[i],0)<0 || (residentScale.w!=0&&distance_to_plane(polygon[i],1)<0))inside=false;
 }
#ifdef PUNISHER_DIAG_TRIVIAL_GS
 inside=true;
#endif
 if(inside) { [unroll] for(uint j=0;j<3;++j)stream.Append(project_screen(screen[j]));stream.RestartStrip();return; }
 for(uint plane=0;plane<(residentScale.w!=0?2:1);++plane) {
   uint m=0;
   for(uint i=0;i<n;++i) {
     ResidentVertex a=polygon[i],b=polygon[(i+1)%n];
     float da=distance_to_plane(a,plane),db=distance_to_plane(b,plane);
     if(da>=0)next[m++]=a;
     if((da>=0)!=(db>=0)) {
       ResidentVertex v=interpolate(a,b,da/(da-db));
       if(plane==0)v.pos.w=0.001;else v.pos.z=residentScale.z*v.pos.w;
       next[m++]=v;
     }
   }
   n=m;for(uint j=0;j<n;++j)polygon[j]=next[j];
 }
 for(uint k=1;k+1<n;++k) {
   stream.Append(project_vertex(polygon[0]));stream.Append(project_vertex(polygon[k]));
   stream.Append(project_vertex(polygon[k+1]));stream.RestartStrip();
 }
}
