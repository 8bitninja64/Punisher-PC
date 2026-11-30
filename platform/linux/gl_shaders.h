// GLSL 3.30 port of src/renderer/nv2a.hlsl (project-authored NV2A shader
// bridge). Register-combiner semantics follow the HLSL line for line; keep the
// two in step. Differences are only spelling: saturate -> clamp, SampleLevel
// -> textureLod, the combiner register file is a shader global instead of an
// array parameter, and every unsigned literal carries a u suffix.
#pragma once

static const char gl_vertex_shader[] = R"GLSL(#version 330 core
layout(std140) uniform State {
    vec4 viewport; uvec4 control; uvec4 stages[8];
    vec4 factor0[8]; vec4 factor1[8]; vec4 finalFactor0; vec4 finalFactor1;
    vec4 textureScale[4]; uvec4 textureFlags; vec4 fogColor;
    uvec4 tests; uvec4 misc; vec4 clearColor; vec4 bumpMatrix[4];
};
layout(location=0) in vec4 position; // pixel x/y, guest depth, reciprocal w
layout(location=1) in vec2 legacy_in;
layout(location=2) in vec4 color0_in;
layout(location=3) in vec4 color1_in;
layout(location=4) in vec4 tc0_in;
layout(location=5) in vec4 tc1_in;
layout(location=6) in vec4 tc2_in;
layout(location=7) in vec4 tc3_in;
layout(location=8) in float fog_in;
noperspective out vec4 color0;
noperspective out vec4 color1;
out vec4 tc0; out vec4 tc1; out vec4 tc2; out vec4 tc3;
noperspective out float fog;
out vec2 legacy;
void main() {
    float w = 1.0 / position.w;
    // glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE): the D3D projection as is.
    gl_Position = vec4((position.x*2.0/viewport.x-1.0)*w,
                       (1.0-position.y*2.0/viewport.y)*w,
                       position.z*viewport.z*w, w);
    color0=color0_in; color1=color1_in;
    tc0=tc0_in; tc1=tc1_in; tc2=tc2_in; tc3=tc3_in;
    fog=fog_in; legacy=legacy_in;
}
)GLSL";

static const char gl_fragment_shader[] = R"GLSL(#version 330 core
layout(std140) uniform State {
    vec4 viewport; uvec4 control; uvec4 stages[8];
    vec4 factor0[8]; vec4 factor1[8]; vec4 finalFactor0; vec4 finalFactor1;
    vec4 textureScale[4]; uvec4 textureFlags; vec4 fogColor;
    uvec4 tests; uvec4 misc; vec4 clearColor; vec4 bumpMatrix[4];
};
uniform sampler2DArray tex0;
uniform sampler2DArray tex1;
uniform sampler2DArray tex2;
uniform sampler2DArray tex3;
noperspective in vec4 color0;
noperspective in vec4 color1;
in vec4 tc0; in vec4 tc1; in vec4 tc2; in vec4 tc3;
noperspective in float fog;
in vec2 legacy;
out vec4 fragColor;

vec4 saturate4(vec4 x){return clamp(x,0.0,1.0);}
vec3 saturate3(vec3 x){return clamp(x,0.0,1.0);}

vec4 texture_sample(uint st, vec3 uv) {
    if ((textureFlags[st]&1u)==0u) return vec4(1.0);
    if(st==0u)return textureLod(tex0,uv,0.0);
    if(st==1u)return textureLod(tex1,uv,0.0);
    if(st==2u)return textureLod(tex2,uv,0.0);
    return textureLod(tex3,uv,0.0);
}
vec4 texture_stage(uint st, vec4 c, vec4 previous) {
    uint mode=(control.w>>(st*5u))&31u;
    if(mode==0u)return vec4(0,0,0,1);
    if(mode==4u)return saturate4(c);
    if(mode==5u) {
        for(uint j=0u;j<4u;++j) {
            bool ge=((tests.w>>(st*4u+j))&1u)!=0u;
            if(ge ? c[j]>=0.0 : c[j]<0.0)discard;
        }
        return vec4(0.0);
    }
    // BUMPENVMAP interprets unsigned blue/green as signed bytes. The
    // -128 endpoint is -128/127, and filtered fractional values stay fractional.
    if(mode==6u) {
        vec2 encoded=previous.bg*255.0;
        vec2 delta=(encoded-vec2(encoded.x>=128.0?256.0:0.0,encoded.y>=128.0?256.0:0.0))/127.0;
        vec4 m=bumpMatrix[st];
        vec2 uv=c.xy+vec2(m.x*delta.x+m.z*delta.y,m.y*delta.x+m.w*delta.y);
        return texture_sample(st,vec3(uv*textureScale[st].xy,0.0));
    }
    // NV_texture_shader dependent AR/GB use normalized, unprojected
    // coordinates from the selected earlier texture result.
    if(mode==15u || mode==16u)
        return texture_sample(st,vec3(mode==15u?previous.ar:previous.gb,0.0));
    float q=c.w==0.0?1.0:c.w;
    vec3 uv=vec3(c.xy/q*textureScale[st].xy,0.0);
    if(mode==3u) {
        if((textureFlags[st]&2u)!=0u) {
            vec3 a=abs(c.xyz);float ma,sc,tc,face;
            if(a.x>=a.y && a.x>=a.z){face=c.x>0.0?0.0:1.0;ma=a.x;sc=c.x>0.0?-c.z:c.z;tc=-c.y;}
            else if(a.y>=a.z){face=c.y>0.0?2.0:3.0;ma=a.y;sc=c.x;tc=c.y>0.0?c.z:-c.z;}
            else{face=c.z>0.0?4.0:5.0;ma=a.z;sc=c.z>0.0?c.x:-c.x;tc=-c.y;}
            if(ma==0.0)ma=1.0;
            uv=vec3((vec2(sc,tc)/ma+1.0)*0.5,face);
        } else uv=vec3(c.xy*textureScale[st].xy,0.0);
    }
    return texture_sample(st,uv);
}
vec4 input_map(vec4 x, uint b) {
    vec4 p=max(x,0.0);
    switch((b>>5u)&7u) {
        case 0u:return p;
        case 1u:return 1.0-saturate4(x);
        case 2u:return 2.0*p-1.0;
        case 3u:return -2.0*p+1.0;
        case 4u:return p-0.5;
        case 5u:return -p+0.5;
        case 6u:return x;
        default:return -x;
    }
}
vec4 output_map(vec4 x, uint mapping) {
    switch(mapping) {
        case 8u:return x-0.5;
        case 16u:return x*2.0;
        case 24u:return (x-0.5)*2.0;
        case 32u:return x*4.0;
        case 48u:return x*0.5;
        default:return x;
    }
}
vec4 r[16];
vec3 read_rgb(uint b) {
    vec4 v=r[b&15u];if((b&16u)!=0u)v=v.aaaa;
    return input_map(v,b).rgb;
}
float read_alpha(uint b) {
    vec4 v=r[b&15u];v=((b&16u)!=0u)?v.aaaa:v.bbbb;
    return input_map(v,b).x;
}
vec4 combine(vec4 t[4]) {
    uint n=min(control.x&255u,8u),flags=control.x>>8u;
    // Identity tails preserve the saturated nonnegative result of the simple
    // first-stage patterns below. Match every word; other programs retain the
    // register-machine path, including writes to any additional registers.
    bool simpleTail=n==1u;
#ifndef PUNISHER_DISABLE_IDENTITY_TAIL
    if(n>1u) {
        simpleTail=true;
        for(uint s=1u;s<8u;++s)
            if(s<n && any(notEqual(stages[s],uvec4(0x0C200000u,0x1C200000u,0xC00u,0xC00u))))simpleTail=false;
    }
#endif
    // The common words avoid the dynamic register machine entirely.
    if(simpleTail && control.y==0xCu && control.z==0x1C80u && stages[0].w==0xC00u) {
        uint icw=stages[0].x,aicw=stages[0].y,ocw=stages[0].z;
        bool diffuse=icw==0x04200000u && aicw==0x14200000u;
        bool modulate=icw==0x08040000u && aicw==0x18140000u;
        bool constant=icw==0x08010000u && aicw==0x18110000u;
        if((diffuse && ocw==0xC00u)||((modulate||constant)&&(ocw==0xC00u||ocw==0x10C00u))) {
            vec4 result=max(constant?factor0[0]:color0,0.0);
            if(!diffuse)result*=max(t[0],0.0);
            if(ocw==0x10C00u)result.rgb*=2.0;
            return saturate4(result);
        }
    }
    for(uint j=0u;j<16u;++j)r[j]=vec4(0.0);
    r[3]=vec4(fogColor.rgb,fog);r[4]=color0;r[5]=color1;
    r[8]=t[0];r[9]=t[1];r[10]=t[2];r[11]=t[3];r[12].a=((control.w&31u)!=0u)?t[0].a:1.0;
    for(uint s=0u;s<n;++s) {
        uint icw=stages[s].x,aicw=stages[s].y,ocw=stages[s].z,aocw=stages[s].w;
        uint fl=ocw>>12u,afl=aocw>>12u;
        r[1]=factor0[((flags&16u)!=0u)?s:0u];r[2]=factor1[((flags&256u)!=0u)?s:0u];
        bool mux=((flags&1u)!=0u)?r[12].a>=0.5:((int(r[12].a*255.0)&1)!=0);
        vec3 A=read_rgb(icw>>24u),B=read_rgb(icw>>16u),C=read_rgb(icw>>8u),D=read_rgb(icw);
        float aA=read_alpha(aicw>>24u),aB=read_alpha(aicw>>16u),aC=read_alpha(aicw>>8u),aD=read_alpha(aicw);
        vec3 ab=((fl&2u)!=0u)?vec3(dot(A,B)):A*B,cd=((fl&1u)!=0u)?vec3(dot(C,D)):C*D;
        vec3 sum=((fl&4u)!=0u)?(mux?cd:ab):ab+cd;
        ab=clamp(output_map(vec4(ab,0.0),fl&56u).xyz,-1.0,1.0);
        cd=clamp(output_map(vec4(cd,0.0),fl&56u).xyz,-1.0,1.0);
        sum=clamp(output_map(vec4(sum,0.0),fl&56u).xyz,-1.0,1.0);
        float aab=aA*aB,acd=aC*aD,ams=((afl&4u)!=0u)?(mux?acd:aab):aab+acd;
        aab=clamp(output_map(vec4(aab),afl&56u).x,-1.0,1.0);
        acd=clamp(output_map(vec4(acd),afl&56u).x,-1.0,1.0);
        ams=clamp(output_map(vec4(ams),afl&56u).x,-1.0,1.0);
        uint dest=(ocw>>4u)&15u;
        if(dest!=0u){r[dest].rgb=ab;if((fl&128u)!=0u)r[dest].a=ab.b;}
        dest=ocw&15u;if(dest!=0u){r[dest].rgb=cd;if((fl&64u)!=0u)r[dest].a=cd.b;}
        dest=(ocw>>8u)&15u;if(dest!=0u)r[dest].rgb=sum;
        dest=(aocw>>4u)&15u;if(dest!=0u)r[dest].a=aab;
        dest=aocw&15u;if(dest!=0u)r[dest].a=acd;
        dest=(aocw>>8u)&15u;if(dest!=0u)r[dest].a=ams;
        r[0]=vec4(0.0);
    }
    vec4 result=r[12];
    if(control.y!=0u||control.z!=0u) {
        uint f0=control.y,f1=control.z,ff=f1&255u;
        r[1]=finalFactor0;r[2]=finalFactor1;
        r[14].rgb=(((ff&64u)!=0u)?1.0-r[5].rgb:r[5].rgb)+(((ff&32u)!=0u)?1.0-r[12].rgb:r[12].rgb);
        if((ff&128u)!=0u)r[14].rgb=saturate3(r[14].rgb);
        r[15].rgb=read_rgb(f1>>24u)*read_rgb(f1>>16u);
        vec3 A=read_rgb(f0>>24u),B=read_rgb(f0>>16u),C=read_rgb(f0>>8u),D=read_rgb(f0);
        result.rgb=D+C*(1.0-A)+B*A;result.a=read_alpha(f1>>8u);
    }
    return saturate4(result);
}
void main() {
    if(misc.y!=0u){fragColor=clearColor;return;}
    vec4 result=color0;
    if(misc.x!=0u) {
        vec4 t[4];t[0]=texture_stage(0u,tc0,vec4(0.0));t[1]=texture_stage(1u,tc1,t[0]);
        t[2]=texture_stage(2u,tc2,t[(misc.z>>16u)&3u]);
        t[3]=texture_stage(3u,tc3,t[(misc.z>>20u)&3u]);
        result=combine(t);
    } else if(viewport.w!=0.0)result*=texture_sample(0u,vec3(legacy*textureScale[0].zw,0.0));
    result=saturate4(result);
    if(tests.x!=0u) {
        uint a=uint(result.a*255.0+0.5),rf=tests.z&255u,f=tests.y;
        bool accepted=f==0x200u?false:f==0x201u?a<rf:f==0x202u?a==rf:f==0x203u?a<=rf:
                  f==0x204u?a>rf:f==0x205u?a!=rf:f==0x206u?a>=rf:true;
        if(!accepted)discard;
    }
    fragColor=result;
}
)GLSL";
