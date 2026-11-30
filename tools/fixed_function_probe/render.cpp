// Propagate archived synthetic GPU arithmetic results through the production
// renderer. This validates pixels/depth, not a resident FFP transport or timing.
#include "cases.h"
#include "nv2a_fixed_state.h"
#define main renderer_regression_main
#include "../../tests/test_renderer.cpp"
#undef main
#include <fstream>
#include <stdexcept>
template<class T> static std::vector<T> read_records(const char *path){
    std::ifstream f(path,std::ios::binary|std::ios::ate);if(!f)throw std::runtime_error("input open");
    auto length=f.tellg();if(length<=0||uint64_t(length)%sizeof(T)||uint64_t(length)/sizeof(T)>20000)throw std::runtime_error("input size");
    std::vector<T> result(size_t(length)/sizeof(T));f.seekg(0);f.read(reinterpret_cast<char*>(result.data()),length);
    if(!f)throw std::runtime_error("input read");return result;
}
int main(int argc,char **argv){try{
    if(argc!=4)return 2;bool live=!std::strcmp(argv[3],"--live");auto cases=read_records<FixedCase>(argv[1]);auto cpu=read_records<FixedResult>(argv[2]),gpu=live?cpu:read_records<FixedResult>(argv[3]);
    if(cases.size()!=cpu.size()||cpu.size()!=gpu.size()||cpu.size()%3)throw std::runtime_error("case dimensions");
    _putenv_s("PUNISHER_RENDERER","d3d11");_putenv_s("PUNISHER_RESIDENT_PROGRAMS","1");if(live)_putenv_s("PUNISHER_RESIDENT_FIXED","1");probe_renderer_init();CHECK(backend&&program_draw&&synchronize);if(live)CHECK(fixed_draw);
    Nv2aSurface s{};s.color_va=0x10000;s.width=s.height=s.clear_width=s.clear_height=64;s.pitch=256;s.bytes_per_pixel=4;s.aa_sx=s.aa_sy=1;s.format=0x28;
    Nv2aRenderState r{};r.color_mask=0x01010101;r.blend_src=1;r.blend_eq=0x8006;r.depth_func=0x201;r.zeta_va=0x20000;r.zeta_pitch=256;
    const uint32_t code[8]={0,(1u<<21)|0x1b,2u<<26,(15u<<12)|(1u<<11),0,(1u<<21)|(3u<<9)|0x1b,2u<<26,(15u<<12)|(1u<<11)|(3u<<3)|1};
    float constants[192][4]{},inputs[3][16][4]{};Nv2aBatch batch{};batch.state=&r;Nv2aProgramBatch raw{};
    raw.program=code;raw.instructions=2;raw.constants=constants;raw.inputs=inputs;raw.count=3;raw.scale[0]=raw.scale[1]=raw.scale[3]=1;raw.legacy[0]=raw.legacy[1]=1;
    uint64_t image_errors=0,coverage_errors=0,depth_errors=0,control_depth_errors=0;unsigned rejected=0,triangles=0,covered=0,depth_cases=0,eye_crossings=0,near_crossings=0,mixed_invalid=0;
    auto snapshot=[&](){synchronize();return std::vector<uint32_t>(reinterpret_cast<uint32_t*>(memory.data()+s.color_va),reinterpret_cast<uint32_t*>(memory.data()+s.color_va)+4096);};
    auto populate=[&](const std::vector<FixedResult> &source,size_t start,bool depth){
        std::memset(inputs,0,sizeof inputs);
        for(unsigned v=0;v<3;++v){std::memcpy(inputs[v][0],source[start+v].values,16);std::memcpy(inputs[v][3],source[start+v].values+4,16);
            if(depth){inputs[v][0][0]=live?inputs[v][0][0]*8+8:v==1?56:8;inputs[v][0][1]=live?inputs[v][0][1]*8+8:v==2?56:8;inputs[v][3][0]=inputs[v][3][2]=0;inputs[v][3][1]=inputs[v][3][3]=1;}
            else {inputs[v][0][0]=inputs[v][0][0]*8+8;inputs[v][0][1]=inputs[v][0][1]*8+8;}}
    };
    auto submit_live=[&](size_t start,bool depth){
        float state[NV2A_FIXED_CONSTANTS][4],vertices[3][9][4]{};const auto &c=cases[start];
        nv2a_fixed_state(state,c.registers,c.composite,c.offset,c.aa[0],c.aa[1],c.flags[2]);
        // Enlarge the same projection for useful synthetic raster coverage.
        for(unsigned row=0;row<2;++row){for(unsigned k=0;k<4;++k)state[row][k]*=8;state[4][row]=state[4][row]*8+8/state[5][row];}
        for(unsigned v=0;v<3;++v){const auto &input=cases[start+v];
            std::memcpy(vertices[v],input.inputs,sizeof input.inputs);
            if(!input.flags[1])std::memcpy(vertices[v][1],input.current_weights,16);
            uint32_t flags=input.flags[0];
            if(depth){flags|=8;vertices[v][3][0]=vertices[v][3][2]=0;vertices[v][3][1]=vertices[v][3][3]=1;}
            std::memcpy(vertices[v][8],&flags,4);
        }
        if(depth)state[6][1]=0;
        const uint32_t indices[3]={0,1,2};Nv2aFixedBatch f{};f.constants=state;f.inputs=vertices;f.indices=indices;
        f.count=f.vertex_count=3;f.scale[0]=f.scale[1]=f.scale[3]=1;f.legacy[0]=f.legacy[1]=1;
        CHECK(fixed_draw(&s,&batch,&f));
        // The source lifetime ends before synchronize; queued data must be owned.
        std::memset(state,0xa5,sizeof state);std::memset(vertices,0xa5,sizeof vertices);
    };
    for(size_t start=0;start<cpu.size();start+=3){if(!cases[start].flags[3])continue;
        bool valid=true,inside=true;unsigned valid_count=0;float min_w=INFINITY,max_w=-INFINITY,min_z=INFINITY,max_z=-INFINITY;
        for(unsigned v=0;v<3;++v){CHECK(!std::memcmp(cpu[start+v].valid,gpu[start+v].valid,16));valid&=cpu[start+v].valid[0]!=0;valid_count+=cpu[start+v].valid[0]!=0;
            min_w=std::min(min_w,cpu[start+v].values[3]);max_w=std::max(max_w,cpu[start+v].values[3]);min_z=std::min(min_z,cpu[start+v].values[2]);max_z=std::max(max_z,cpu[start+v].values[2]);
            auto *p=cpu[start+v].values;inside&=p[3]>=.001f&&p[2]>=0&&p[2]<16777215;}
        if(!valid){++rejected;mixed_invalid+=valid_count!=0;continue;}++triangles;
        eye_crossings+=min_w<.001f&&max_w>=.001f;near_crossings+=min_w>=.001f&&min_z<0&&max_z>=0;
        std::vector<uint32_t> images[2];r.depth_test_enable=r.depth_write=0;
        for(unsigned mode=0;mode<2;++mode){backend->clear(&s,&r,0xf3,0xff102030,0xffffff00);
            if(mode&&live)submit_live(start,false);else{populate(mode?gpu:cpu,start,false);CHECK(program_draw(&s,&batch,&raw));}images[mode]=snapshot();}
        bool nonempty=false;for(unsigned pixel=0;pixel<4096;++pixel){bool a=images[0][pixel]!=0xff102030,b=images[1][pixel]!=0xff102030;nonempty|=a;coverage_errors+=a!=b;
            for(unsigned k=0;k<4;++k)image_errors+=std::abs(int((images[0][pixel]>>(k*8))&255)-int((images[1][pixel]>>(k*8))&255))>1;}
        covered+=nonempty;if(!inside||(live&&!nonempty))continue;++depth_cases;
        for(unsigned mode=0;mode<2;++mode){r.depth_test_enable=r.depth_write=1;r.depth_func=0x201;backend->clear(&s,&r,0xf3,0xff000000,0xffffff00);
            Nv2aVertex vertices[3]{};for(unsigned v=0;v<3;++v){vertices[v].x=live?cpu[start+v].values[0]*8+8:v==1?56:8;vertices[v].y=live?cpu[start+v].values[1]*8+8:v==2?56:8;vertices[v].z=cpu[start+v].values[2];vertices[v].rhw=1/cpu[start+v].values[3];vertices[v].color0[0]=vertices[v].color0[3]=1;vertices[v].fog=1;}
            Nv2aBatch base{};base.state=&r;base.vertices=vertices;base.count=3;backend->draw(&s,&base);
            r.depth_func=0x202;r.depth_write=0;if(mode&&live)submit_live(start,true);else{populate(mode?gpu:cpu,start,true);CHECK(program_draw(&s,&batch,&raw));}images[mode]=snapshot();
            if(!mode){if(live){bool green=false;for(auto pixel:images[mode])green|=pixel==0xff00ff00;control_depth_errors+=!green;}else control_depth_errors+=images[mode][12*64+12]!=0xff00ff00;}
        }
        uint64_t before=depth_errors;for(unsigned pixel=0;pixel<4096;++pixel)depth_errors+=images[0][pixel]!=images[1][pixel];
        if(depth_errors!=before&&depth_errors-before>0&&depth_cases<15)std::printf("depth case=%zu differing_pixels=%llu\n",start/3,(unsigned long long)(depth_errors-before));
    }
    CHECK(covered>0&&depth_cases>0&&rejected>0&&eye_crossings>0&&near_crossings>0&&mixed_invalid>0);
    std::printf("{\"triangles\":%u,\"covered\":%u,\"rejected_batches\":%u,\"mixed_invalid\":%u,\"eye_crossings\":%u,\"near_crossings\":%u,\"coverage_errors\":%llu,\"channel_errors\":%llu,\"depth_cases\":%u,\"depth_pixel_errors\":%llu,\"control_depth_errors\":%llu,\"other_failures\":%d}\n",triangles,covered,rejected,mixed_invalid,eye_crossings,near_crossings,(unsigned long long)coverage_errors,(unsigned long long)image_errors,depth_cases,(unsigned long long)depth_errors,(unsigned long long)control_depth_errors,failures);
    probe_renderer_shutdown();return failures||coverage_errors||image_errors||depth_errors||control_depth_errors?1:0;
}catch(const std::exception &e){std::fprintf(stderr,"fixed render probe: %s\n",e.what());return 1;}}
