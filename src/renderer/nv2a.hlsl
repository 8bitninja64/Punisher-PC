// Project-authored NV2A shader bridge. Register-combiner semantics follow
// the pinned scalar evaluator; source game programs remain private.
cbuffer State : register(b0) {
    float4 viewport; // width, height, inverse depth range, legacy textured
    uint4 control;   // combiner control, final0, final1, stage program
    uint4 stages[8]; // color ICW, alpha ICW, color OCW, alpha OCW
    float4 factor0[8];
    float4 factor1[8];
    float4 finalFactor0, finalFactor1;
    float4 textureScale[4]; // raw xy scale, legacy xy scale
    uint4 textureFlags;     // valid bit 0, cube bit 1
    float4 fogColor;
    uint4 tests; // alpha enabled, function, reference, clip-plane bits
    uint4 misc;  // use combiners, clear mode, other stage input, unused
    float4 clearColor;
    float4 bumpMatrix[4]; // 00, 01, 10, 11; decoded from NV097 register order
};
Texture2DArray<float4> tex0 : register(t0);
Texture2DArray<float4> tex1 : register(t1);
Texture2DArray<float4> tex2 : register(t2);
Texture2DArray<float4> tex3 : register(t3);
SamplerState sampler0 : register(s0);
SamplerState sampler1 : register(s1);
SamplerState sampler2 : register(s2);
SamplerState sampler3 : register(s3);

struct VertexIn {
    float4 position : POSITION; // pixel x/y, guest depth, reciprocal w
    float2 legacy : TEXCOORD5;
    float4 color0 : COLOR0;
    float4 color1 : COLOR1;
    float4 tc0 : TEXCOORD0;
    float4 tc1 : TEXCOORD1;
    float4 tc2 : TEXCOORD2;
    float4 tc3 : TEXCOORD3;
    float fog : TEXCOORD4;
};
struct PixelIn {
    float4 position : SV_Position;
    noperspective float4 color0 : COLOR0;
    noperspective float4 color1 : COLOR1;
    float4 tc0 : TEXCOORD0;
    float4 tc1 : TEXCOORD1;
    float4 tc2 : TEXCOORD2;
    float4 tc3 : TEXCOORD3;
    noperspective float fog : TEXCOORD4;
    float2 legacy : TEXCOORD5;
};
PixelIn vs_main(VertexIn i) {
    PixelIn o;
    float w = 1.0 / i.position.w;
    o.position = float4((i.position.x*2.0/viewport.x-1.0)*w,
                       (1.0-i.position.y*2.0/viewport.y)*w,
                       i.position.z*viewport.z*w,w);
    o.color0=i.color0; o.color1=i.color1;
    o.tc0=i.tc0;o.tc1=i.tc1;o.tc2=i.tc2;o.tc3=i.tc3;
    o.fog=i.fog;o.legacy=i.legacy;
    return o;
}
// Specialised pixel shaders (PUNISHER_PS_SPEC, d3d11_renderer.cpp ps_spec):
// the combiner words and other per-state control values become compile-time
// constants, so the register machine below folds to straight-line code.
// The arithmetic is the same source; only control flow is resolved early.
#ifdef PUNISHER_PS_SPEC
static const uint4 K_CONTROL=SPEC_CONTROL;
static const uint4 K_STAGES[8]=SPEC_STAGES;
static const uint4 K_TEXFLAGS=SPEC_TEXFLAGS;
#define K_TEST_ENABLE SPEC_TEST_ENABLE
#define K_TEST_FUNC SPEC_TEST_FUNC
#define K_CLIP_BITS SPEC_CLIP_BITS
#define K_USE_RC SPEC_USE_RC
#define K_CLEAR SPEC_CLEAR
#define K_OTHER_INPUT SPEC_OTHER_INPUT
#define K_LEGACY SPEC_LEGACY
#define K_STAGE_LOOP [unroll]
#else
#define K_CONTROL control
#define K_STAGES stages
#define K_TEXFLAGS textureFlags
#define K_TEST_ENABLE tests.x
#define K_TEST_FUNC tests.y
#define K_CLIP_BITS tests.w
#define K_USE_RC misc.x
#define K_CLEAR misc.y
#define K_OTHER_INPUT misc.z
#define K_LEGACY (viewport.w!=0)
#define K_STAGE_LOOP [loop]
#endif
float4 texture_sample(uint st,float3 uv) {
    if (!(K_TEXFLAGS[st]&1)) return 1.0;
    if(st==0)return tex0.SampleLevel(sampler0,uv,0);
    if(st==1)return tex1.SampleLevel(sampler1,uv,0);
    if(st==2)return tex2.SampleLevel(sampler2,uv,0);
    return tex3.SampleLevel(sampler3,uv,0);
}
float4 texture_stage(uint st,float4 c,float4 previous) {
    uint mode=(K_CONTROL.w>>(st*5))&31;
    if(mode==0)return float4(0,0,0,1);
    if(mode==4)return saturate(c);
    if(mode==5) {
        [unroll] for(uint j=0;j<4;++j) {
            bool ge=((K_CLIP_BITS>>(st*4+j))&1)!=0;
            if(ge ? c[j]>=0.0 : c[j]<0.0)discard;
        }
        return 0.0;
    }
    // BUMPENVMAP interprets unsigned blue/green as signed bytes. The
    // -128 endpoint is -128/127, and filtered fractional values stay fractional.
    if(mode==6) {
        float2 encoded=previous.bg*255.0;
        float2 delta=(encoded-float2(encoded.x>=128?256:0,encoded.y>=128?256:0))/127.0;
        float4 m=bumpMatrix[st];
        float2 uv=c.xy+float2(m.x*delta.x+m.z*delta.y,m.y*delta.x+m.w*delta.y);
        return texture_sample(st,float3(uv*textureScale[st].xy,0));
    }
    // NV_texture_shader dependent AR/GB use normalized, unprojected
    // coordinates from the selected earlier texture result.
    if(mode==15 || mode==16)
        return texture_sample(st,float3(mode==15?previous.ar:previous.gb,0));
    float q=c.w==0.0?1.0:c.w;
    float3 uv=float3(c.xy/q*textureScale[st].xy,0);
    if(mode==3) {
        if(K_TEXFLAGS[st]&2) {
            float3 a=abs(c.xyz);float ma,sc,tc,face;
            if(a.x>=a.y && a.x>=a.z){face=c.x>0?0:1;ma=a.x;sc=c.x>0?-c.z:c.z;tc=-c.y;}
            else if(a.y>=a.z){face=c.y>0?2:3;ma=a.y;sc=c.x;tc=c.y>0?c.z:-c.z;}
            else{face=c.z>0?4:5;ma=a.z;sc=c.z>0?c.x:-c.x;tc=-c.y;}
            if(ma==0)ma=1;
            uv=float3((float2(sc,tc)/ma+1)*0.5,face);
        } else uv=float3(c.xy*textureScale[st].xy,0);
    }
    return texture_sample(st,uv);
}
float4 input_map(float4 x,uint b) {
    float4 p=max(x,0.0);
    switch((b>>5)&7) {
        case 0:return p;
        case 1:return 1.0-saturate(x);
        case 2:return 2.0*p-1.0;
        case 3:return -2.0*p+1.0;
        case 4:return p-0.5;
        case 5:return -p+0.5;
        case 6:return x;
        default:return -x;
    }
}
float4 output_map(float4 x,uint mapping) {
    switch(mapping) {
        case 8:return x-0.5;
        case 16:return x*2.0;
        case 24:return (x-0.5)*2.0;
        case 32:return x*4.0;
        case 48:return x*0.5;
        default:return x;
    }
}
float3 read_rgb(float4 r[16],uint b) {
    float4 v=r[b&15];if(b&16)v=v.aaaa;
    return input_map(v,b).rgb;
}
float read_alpha(float4 r[16],uint b) {
    float4 v=r[b&15];v=(b&16)?v.aaaa:v.bbbb;
    return input_map(v,b).x;
}
float4 combine(PixelIn i,float4 t[4]) {
    uint n=min(K_CONTROL.x&255,8),flags=K_CONTROL.x>>8;
    // Identity tails preserve the saturated nonnegative result of the simple
    // first-stage patterns below. Match every word; other programs retain the
    // register-machine path, including writes to any additional registers.
    bool simpleTail=n==1;
#ifndef PUNISHER_DISABLE_IDENTITY_TAIL
    if(n>1) {
        simpleTail=true;
        [unroll]for(uint s=1;s<8;++s)
            if(s<n && any(K_STAGES[s]!=uint4(0x0C200000,0x1C200000,0xC00,0xC00)))simpleTail=false;
    }
#endif
    // The common words avoid the dynamic register machine entirely.
    if(simpleTail && K_CONTROL.y==0xC && K_CONTROL.z==0x1C80 && K_STAGES[0].w==0xC00) {
        uint icw=K_STAGES[0].x,aicw=K_STAGES[0].y,ocw=K_STAGES[0].z;
        bool diffuse=icw==0x04200000 && aicw==0x14200000;
        bool modulate=icw==0x08040000 && aicw==0x18140000;
        bool constant=icw==0x08010000 && aicw==0x18110000;
        if((diffuse && ocw==0xC00)||((modulate||constant)&&(ocw==0xC00||ocw==0x10C00))) {
            float4 result=max(constant?factor0[0]:i.color0,0.0);
            if(!diffuse)result*=max(t[0],0.0);
            if(ocw==0x10C00)result.rgb*=2.0;
            return saturate(result);
        }
    }
    float4 r[16];[unroll]for(uint j=0;j<16;++j)r[j]=0;
    r[3]=float4(fogColor.rgb,i.fog);r[4]=i.color0;r[5]=i.color1;
    r[8]=t[0];r[9]=t[1];r[10]=t[2];r[11]=t[3];r[12].a=(K_CONTROL.w&31)?t[0].a:1;
    K_STAGE_LOOP for(uint s=0;s<n;++s) {
        uint icw=K_STAGES[s].x,aicw=K_STAGES[s].y,ocw=K_STAGES[s].z,aocw=K_STAGES[s].w;
        uint fl=ocw>>12,afl=aocw>>12;
        r[1]=factor0[(flags&16)?s:0];r[2]=factor1[(flags&256)?s:0];
        bool mux=(flags&1)?r[12].a>=0.5:(((int)(r[12].a*255.0)&1)!=0);
        float3 A=read_rgb(r,icw>>24),B=read_rgb(r,icw>>16),C=read_rgb(r,icw>>8),D=read_rgb(r,icw);
        float aA=read_alpha(r,aicw>>24),aB=read_alpha(r,aicw>>16),aC=read_alpha(r,aicw>>8),aD=read_alpha(r,aicw);
        float3 ab=(fl&2)?dot(A,B).xxx:A*B,cd=(fl&1)?dot(C,D).xxx:C*D;
        float3 sum=(fl&4)?(mux?cd:ab):ab+cd;
        ab=clamp(output_map(float4(ab,0),fl&56).xyz,-1,1);
        cd=clamp(output_map(float4(cd,0),fl&56).xyz,-1,1);
        sum=clamp(output_map(float4(sum,0),fl&56).xyz,-1,1);
        float aab=aA*aB,acd=aC*aD,ams=(afl&4)?(mux?acd:aab):aab+acd;
        aab=clamp(output_map(aab.xxxx,afl&56).x,-1,1);
        acd=clamp(output_map(acd.xxxx,afl&56).x,-1,1);
        ams=clamp(output_map(ams.xxxx,afl&56).x,-1,1);
        uint dest=(ocw>>4)&15;
        if(dest){r[dest].rgb=ab;if(fl&128)r[dest].a=ab.b;}
        dest=ocw&15;if(dest){r[dest].rgb=cd;if(fl&64)r[dest].a=cd.b;}
        dest=(ocw>>8)&15;if(dest)r[dest].rgb=sum;
        dest=(aocw>>4)&15;if(dest)r[dest].a=aab;
        dest=aocw&15;if(dest)r[dest].a=acd;
        dest=(aocw>>8)&15;if(dest)r[dest].a=ams;
        r[0]=0;
    }
    float4 result=r[12];
    if(K_CONTROL.y||K_CONTROL.z) {
        uint f0=K_CONTROL.y,f1=K_CONTROL.z,ff=f1&255;
        r[1]=finalFactor0;r[2]=finalFactor1;
        r[14].rgb=((ff&64)?1-r[5].rgb:r[5].rgb)+((ff&32)?1-r[12].rgb:r[12].rgb);
        if(ff&128)r[14].rgb=saturate(r[14].rgb);
        r[15].rgb=read_rgb(r,f1>>24)*read_rgb(r,f1>>16);
        float3 A=read_rgb(r,f0>>24),B=read_rgb(r,f0>>16),C=read_rgb(r,f0>>8),D=read_rgb(r,f0);
        result.rgb=D+C*(1-A)+B*A;result.a=read_alpha(r,f1>>8);
    }
    return saturate(result);
}
float4 ps_main(PixelIn i) : SV_Target {
#ifdef PUNISHER_DIAG_TRIVIAL_PS
    return i.color0*tex0.SampleLevel(sampler0,float3(i.tc0.xy/(i.tc0.w==0?1:i.tc0.w)*textureScale[0].xy,0),0);
#endif
    if(K_CLEAR)return clearColor;
    float4 result=i.color0;
    if(K_USE_RC) {
        float4 t[4];t[0]=texture_stage(0,i.tc0,0);t[1]=texture_stage(1,i.tc1,t[0]);
        t[2]=texture_stage(2,i.tc2,t[(K_OTHER_INPUT>>16)&3]);
        t[3]=texture_stage(3,i.tc3,t[(K_OTHER_INPUT>>20)&3]);
        result=combine(i,t);
    } else if(K_LEGACY)result*=texture_sample(0,float3(i.legacy*textureScale[0].zw,0));
    result=saturate(result);
    if(K_TEST_ENABLE) {
        uint a=(uint)(result.a*255.0+0.5),r=tests.z&255,f=K_TEST_FUNC;
        bool accepted=f==0x200?false:f==0x201?a<r:f==0x202?a==r:f==0x203?a<=r:
                  f==0x204?a>r:f==0x205?a!=r:f==0x206?a>=r:true;
        if(!accepted)discard;
    }
    return result;
}
