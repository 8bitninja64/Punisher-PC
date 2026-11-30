#include <cstdio>
#include <cstring>
extern "C" {
#include "nv2a_backend.h"
void owned_group_enable(int);void owned_group_flush();
int owned_group_draw(int (*)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aFixedBatch*),const Nv2aSurface*,const Nv2aBatch*,const Nv2aFixedBatch*);
}
static unsigned calls,failures,expected_count;static float expected[2],expected_constant;
static int receive(const Nv2aSurface*,const Nv2aBatch*,const Nv2aFixedBatch*r){
 ++calls;if(r->count!=expected_count||r->constants[0][0]!=expected_constant)++failures;
 for(unsigned i=0;i<r->count;++i)if(r->inputs[r->indices[i]][0][0]!=expected[i/3])++failures;
 return 1;
}
int main(){
 Nv2aSurface s{};Nv2aRenderState state{};Nv2aBatch b{};b.state=&state;
 float input[3][9][4]{},constants[NV2A_FIXED_CONSTANTS][4]{};uint32_t indices[3]={0,1,2};
 Nv2aFixedBatch r{};r.inputs=input;r.constants=constants;r.indices=indices;r.count=r.vertex_count=3;
 owned_group_enable(1);expected_count=6;expected[0]=1;expected[1]=2;expected_constant=3;
 constants[0][0]=3;
 for(unsigned n=1;n<=2;++n){for(auto &v:input)v[0][0]=float(n);if(!owned_group_draw(receive,&s,&b,&r))++failures;}
 std::memset(input,0,sizeof input);std::memset(constants,0,sizeof constants);indices[0]=2;
 owned_group_flush();if(calls!=1)++failures;
 // Changing constants must flush prior ownership before admitting the next strip.
 calls=0;expected_count=3;expected[0]=4;expected_constant=5;
 for(auto &v:input)v[0][0]=4;constants[0][0]=5;owned_group_draw(receive,&s,&b,&r);
 constants[0][0]=6;owned_group_draw(receive,&s,&b,&r);if(calls!=1)++failures;
 expected_constant=6;owned_group_flush();if(calls!=2)++failures;
 // Unsupported query state uses direct renderer delivery after draining prior work.
 calls=0;constants[0][0]=6;owned_group_draw(receive,&s,&b,&r);
 state.zpass_enable=1;owned_group_draw(receive,&s,&b,&r);if(calls!=2)++failures;
 owned_group_flush();if(calls!=2)++failures;
 owned_group_enable(0);owned_group_draw(receive,&s,&b,&r);if(calls!=3)++failures;
 std::printf("borrowed mutation, rebasing, state boundary, query fallback, disable: failures=%u\n",failures);
 return failures?1:0;
}
