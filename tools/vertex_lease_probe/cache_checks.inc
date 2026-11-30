#include <thread>
extern "C" void reference_decode_split(const void*,uint32_t,uint32_t,float*);
extern "C" int probe_decoded_selftest(){
 uint32_t attrs[16][4]{},values[3][4]={{0x80A00000,20,2,3},{0x80A10000,4,0,4},{0x80A0000c,20,2,2}};std::memcpy(attrs,values,sizeof values);
 uint32_t indices[3]={0,1,0},stream[3]={0,1,0},vertices=2;float inputs[24]{},expected[24]{};int skip=0;
 auto memory=reinterpret_cast<uint8_t*>(xbox_GetMemoryOffset()+0x80000000ull);
 auto decode=[&](){for(unsigned i=0;i<2;++i)reference_decode_split(memory,0xA00000+i*20,0xA10000+i*4,inputs+i*12);};
 auto begin=[&](int mode){return decoded_input_cache::begin(5,7,1,0,attrs,3,indices,inputs,stream,&vertices,&skip,mode);};
 auto p=begin(1);if(!p||skip)return 1;decode();std::memcpy(expected,inputs,sizeof inputs);probe_decoded_finish(p,inputs,stream,vertices);
 std::memset(inputs,0xFF,sizeof inputs);vertices=0;p=begin(1);if(!p||!skip||vertices!=2||std::memcmp(inputs,expected,sizeof inputs))return 2;probe_decoded_finish(p,inputs,stream,vertices);
 *reinterpret_cast<uint32_t*>(xbox_GetMemoryOffset()+0xF0A10000ull)=0x12345678;
 p=begin(2);if(!p||skip||p->hit)return 3;decode();probe_decoded_finish(p,inputs,stream,vertices);
 p=begin(2);if(!p||skip||!p->hit)return 4;decode();probe_decoded_finish(p,inputs,stream,vertices);
 if(decoded_input_cache::verified!=1)return 5;
 indices[2]=1;stream[2]=1;p=begin(1);if(!p||skip)return 6;decode();probe_decoded_finish(p,inputs,stream,vertices);
 attrs[0][0]=0x10000;attrs[2][0]=0x1000c;if(begin(1)||skip)return 7;
 std::memcpy(attrs,values,sizeof values);p=begin(1);if(!p||!skip)return 8;
 unsigned before=probe_fault_count();std::atomic<bool> done{false};
 std::thread writer([&]{*reinterpret_cast<volatile uint32_t*>(xbox_GetMemoryOffset()+0x80A10000ull)=0x87654321;done=true;});
 auto deadline=GetTickCount64()+5000;while(probe_fault_count()==before&&GetTickCount64()<deadline)Sleep(1);
 bool blocked=probe_fault_count()>before&&!done.load();probe_decoded_finish(p,inputs,stream,vertices);
 while(!done.load()&&GetTickCount64()<deadline)Sleep(1);if(!done.load())stop("cache writer did not resume");writer.join();if(!blocked)return 9;
 p=begin(1);if(!p||skip)return 10;decode();probe_decoded_finish(p,inputs,stream,vertices);
 Nv2aSurface surface{};surface.color_va=0x80A00000;surface.width=surface.height=surface.clear_width=surface.clear_height=16;surface.pitch=64;surface.bytes_per_pixel=4;surface.aa_sx=surface.aa_sy=1;surface.format=0x28;
 Nv2aRenderState state{};state.color_mask=0x01010101;backend.clear(&surface,&state,0xF0,0xFFABCDEF,0);
 if(begin(1)||skip)return 11;present_sync_callback();
 std::printf("decoded cache: fresh decoder, owned hit, alias mutation, verification hit, exact index key, unknown fallback, blocked writer and GPU exclusion pass\n");return 0;
}
