// Isolated semantic probe for the current CPU fixed-function contract.
// No production shader registration, drawing, cache or guest state changes.
ByteAddressBuffer cases : register(t0);
struct Result { float4 pos,d0,d1,fog,t0,t1,t2,t3;uint4 valid; };
RWStructuredBuffer<Result> result : register(u0);
cbuffer Dimensions : register(b0) { uint count;uint3 padding; };
uint U(uint b,uint offset) { return cases.Load(b+offset); }
float F(uint b,uint offset) { return asfloat(U(b,offset)); }
float4 F4(uint b,uint offset) { return asfloat(cases.Load4(b+offset)); }
float4 saturate_ordered(float4 v) { return float4(v.x<0?0:v.x>1?1:v.x,v.y<0?0:v.y>1?1:v.y,v.z<0?0:v.z>1?1:v.z,v.w<0?0:v.w>1?1:v.w); }
float product3(float3 a,float3 b) { precise float v=a.x*b.x+a.y*b.y;v=v+a.z*b.z;return v; }
float product4(float4 a,float4 b) { precise float v=a.x*b.x+a.y*b.y;v=v+a.z*b.z;v=v+a.w*b.w;return v; }
float4 skin(uint b,uint mode,uint address,float4 p,float4 weights) {
    precise float4 value=0;precise float remaining=1;
    uint n=mode?(mode+3)/2:1;
    [loop] for(uint slot=0;slot<n;++slot){
        precise float weight=mode?weights[slot]:1;
        if((mode&1)&&slot==n-1)weight=remaining;
        remaining=remaining-weight;
        precise float4 transformed;
        [unroll] for(uint row=0;row<4;++row)transformed[row]=product4(F4(b,address+slot*64+row*16),p);
        value=value+weight*transformed;
    }
    return value;
}
[numthreads(64,1,1)]
void main(uint3 id:SV_DispatchThreadID) {
    if(id.x>=count)return;
    uint b=id.x*8448,flags=U(b,8416);
    Result o=(Result)0;
    if(!(flags&1)){result[id.x]=o;return;}
    precise float4 p=F4(b,8272);
    precise float4 weights=U(b,8420)?F4(b,8288):F4(b,8400);
    uint mode=U(b,0x0328);
    bool prepared=U(b,8428)!=0;
    if(!prepared&&mode>=1&&mode<=6)p=skin(b,mode,0x0480,p,weights);
    precise float4 clip;
    [unroll] for(uint row=0;row<4;++row)clip[row]=product4(F4(b,8192+row*16),p);
    precise float w=prepared?F(b,8316):clip.w;
    if(abs(w)<=1e-6){result[id.x]=o;return;}
    float4 offset=F4(b,8256),aa=F4(b,8432);
    precise float4 pos=float4((clip.x/w+offset.x)*aa.x,(clip.y/w+offset.y)*aa.y,clip.z/w+offset.z,w);
    o.pos=pos;o.valid.x=1;
    bool have_color=(flags&8)!=0;
    float4 vc=F4(b,8320);
    precise float4 color=have_color?vc:float4(1,1,1,1);
    if(U(b,0x0314)&&(flags&4)){
        precise float4 normal=F4(b,8304);
        precise float3 eye,n;
        if(mode>=1&&mode<=6){normal.w=0;n=skin(b,mode,0x0580,normal,weights).xyz;eye=p.xyz;}
        else {
            [unroll] for(uint row=0;row<3;++row){float4 m=F4(b,0x0480+row*16);
                eye[row]=product3(m.xyz,p.xyz)+m.w;n[row]=product3(m.xyz,normal.xyz);}
        }
        precise float len=sqrt(product3(n,n));
        if(len>1e-8)n=n/len;
        if(U(b,8424)&&product3(n,eye)>0)n=-n;
        uint mask=U(b,0x03bc),material=U(b,0x0298);
        color=float4(F(b,0x0a10),F(b,0x0a14),F(b,0x0a18),0);
        [loop] for(uint light=0;light<8;++light){
            uint kind=(mask>>(2*light))&3,address=0x1000+light*128;
            if(!kind)continue;
            precise float3 direction;precise float attenuation=1;
            if(kind==1)direction=float3(F(b,address+0x34),F(b,address+0x38),F(b,address+0x3c));
            else {
                direction=float3(F(b,address+0x5c),F(b,address+0x60),F(b,address+0x64))-eye;
                precise float distance=sqrt(product3(direction,direction));float range=F(b,address+0x24);
                if(distance>range&&range>0)continue;
                if(distance>1e-8)direction=direction/distance;
                attenuation=F(b,address+0x68)+F(b,address+0x6c)*distance+F(b,address+0x70)*distance*distance;
                attenuation=attenuation>1e-8?1/attenuation:1;
            }
            precise float diffuse=product3(n,direction);if(diffuse<0)diffuse=0;
            [unroll] for(uint k=0;k<3;++k){
                precise float ambient=F(b,address+k*4),light_color=F(b,address+12+k*4);
                if(have_color&&((material>>2)&3)==1)ambient=ambient*vc[k];
                if(have_color&&((material>>4)&3)==1)light_color=light_color*vc[k];
                color[k]=color[k]+attenuation*(ambient+light_color*diffuse);
            }
        }
        color.w=have_color&&((material>>4)&3)==1?vc.w:F(b,0x03b4);
    }
    o.d0=saturate_ordered(color);
    o.t0=F4(b,8336);o.t1=F4(b,8352);o.t2=F4(b,8368);o.t3=F4(b,8384);
    result[id.x]=o;
}
