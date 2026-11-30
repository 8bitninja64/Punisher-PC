#include "cases.h"
#define main upstream_backend_main
#define s_backend fixture_backend_callbacks
#include "nv2a_ffp_backend_test.c"
#undef s_backend
#undef main
/* Same C translation unit exposes the actual static ffp_vertex implementation
 * to this isolated oracle. Its code and state are not copied or rewritten. */
#include "nv2a_pb_exec.c"
#include "fixture_setup.h"
#include "preflight.h"

unsigned fixed_case_count(void){return 2*7*128*3;}
int fixed_cases(FixedCase *cases,FixedResult *reference,int flip){
    if(flip)_putenv_s("RECOMP_FFP_FLIP_NORMALS","1");
    else _putenv_s("RECOMP_FFP_FLIP_NORMALS","");
    if(upstream_backend_main())return 0;
    m(0x0208,8);m(0x0200,64<<16);m(0x0204,64<<16);m(0x020C,(256<<16)|256);
    unsigned at=0;
    for(unsigned sample=1;sample<=128;++sample)for(unsigned mode=0;mode<7;++mode){
        setup(mode,sample);
        for(unsigned light=2;light<8;++light){unsigned base=0x1000+light*128;
            for(unsigned k=0;k<3;++k){mf(base+k*4,.01f*(light+k));mf(base+12+k*4,.02f*(1+k));
                mf(base+0x34+k*4,k==2?1:.125f*(light-k));mf(base+0x5c+k*4,.5f*(light+k));}
            mf(base+0x24,10);mf(base+0x68,.75f);mf(base+0x6c,.125f);mf(base+0x70,.03125f);}
        if(sample%4==0)m(0x03BC,(sample*977u)&0xffff);
        if(sample%11==0)mf(0x06bc,-1); /* retain negative homogeneous w */
        if(sample%13==0)mf(0x06bc,0);  /* degenerate w: exact rejection */
        if(sample%17==0)mf(0x06bc,1e-7f);
        if(sample%31==0)m(0x1760,0); /* absent position */
        if(sample>=120&&sample<=123){
            const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
            for(unsigned matrix=0;matrix<4;++matrix)for(unsigned k=0;k<16;++k)mf(0x0480+matrix*64+k*4,identity[k]);
            m(0x1760,2|(4<<4)|(16<<8));
            for(unsigned v=0;v<3;++v){putf(0x200c+16*v,1);
                for(unsigned k=0;k<4;++k){putf(0x7000+16*v+k*4,k==0?1:0);mf(0x1a10+k*4,k==0?1:0);}}
            if(sample==120){mf(0x06b0,1);mf(0x06bc,-3);} // mixed-sign w
            if(sample==121){mf(0x06bc,1);mf(0x06a0,1);mf(0x06a8,0);mf(0x06ac,-3);} // crosses near Z
            if(sample==122){mf(0x06b0,1);mf(0x06bc,-2);} // one valid, two singular
            if(sample==123){mf(0x06b0,.00075f);mf(0x06bc,-.001f);} // crosses clipper w floor
        }
        if(sample>=124){
            /* Exact threshold and its adjacent representable values. Force
             * eye.w=1 in every mode so the boundary is not only approximate. */
            float boundary=sample==124?nextafterf(1e-6f,0):sample==126?nextafterf(1e-6f,INFINITY):
                sample==128?-nextafterf(1e-6f,INFINITY):sample==127?-1e-6f:1e-6f;
            m(0x1760,2|(4<<4)|(16<<8));mf(0x06bc,boundary);
            for(unsigned v=0;v<3;++v){putf(0x200c+16*v,1);
                for(unsigned k=0;k<4;++k){putf(0x7000+16*v+k*4,k==0?1:0);mf(0x1a10+k*4,k==0?1:0);}}
        }
        const float offset[4]={.125f*(sample%7),-.25f*(sample%3),.5f,0};
        nv2a_vsh_set_constant(59,offset);s_gpu.aa_sx=1+(sample&1);s_gpu.aa_sy=1+((sample>>1)&1);
        for(unsigned vertex=0;vertex<3;++vertex,++at){FixedCase *c=&cases[at];FixedResult *r=&reference[at];
            memset(c,0,sizeof *c);memset(r,0,sizeof *r);memcpy(c->registers,s_reg,sizeof s_reg);
            memcpy(c->composite,s_gpu.composite,sizeof c->composite);memcpy(c->offset,offset,16);
            const VertexAttr *attrs[8]={&s_gpu.attr[0],&s_gpu.attr[1],&s_gpu.attr[2],color_attr(),texcoord_attr(),&s_gpu.attr[10],&s_gpu.attr[11],&s_gpu.attr[12]};
            for(unsigned a=0;a<8;++a)if(fetch_attr(attrs[a],vertex,c->inputs[a]))c->flags[0]|=1u<<a;
            memcpy(c->current_weights,s_gpu.imm_attr[1],16);c->flags[1]=s_gpu.attr[1].size!=0;c->flags[2]=flip;
            c->aa[0]=s_gpu.aa_sx;c->aa[1]=s_gpu.aa_sy;
            Nv2aVshOutput out;memset(&out,0,sizeof out);r->valid[0]=ffp_vertex(vertex,&out);
            if(r->valid[0])memcpy(r->values,&out,sizeof out);
            FixedCase *split=&cases[fixed_case_count()/2+at];*split=*c;
            float exact_w=0;const float *weights=c->flags[1]?c->inputs[1]:c->current_weights;
            int accepted=(c->flags[0]&1)&&fixed_prepare_position(mode,(const float *)&s_reg[0x0480/4],
                c->composite,c->inputs[0],weights,split->inputs[0],&exact_w);
            CHECK(accepted==(int)r->valid[0]);
            if(accepted)CHECK(!memcmp(&exact_w,&out.pos[3],4));
            split->inputs[2][3]=exact_w;split->flags[3]=1;
            reference[fixed_case_count()/2+at]=*r;
        }
    }
    return !s_fail&&at==fixed_case_count()/2;
}
