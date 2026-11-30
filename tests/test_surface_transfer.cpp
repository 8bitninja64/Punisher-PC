#include "surface_transfer.h"
#include <vector>
#include <cstdio>
#include <chrono>

template<unsigned Bytes> int check(unsigned w,unsigned h) {
    size_t pitch=size_t(w)*Bytes+19;
    std::vector<uint8_t> linear(pitch*h+2,0xA5),sw(size_t(w)*h*Bytes+2,0x5A),expected=sw;
    for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x)
        for(unsigned b=0;b<Bytes;++b)linear[1+y*pitch+x*Bytes+b]=uint8_t(x*43+y*71+b*113);
    // Independent bit-deposit reference, including unequal dimensions.
    uint32_t mx,my;xbox_swizzle_masks(w,h,&mx,&my);
    for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x) {
        size_t offset=(swizzle_deposit(x,mx)|swizzle_deposit(y,my))*Bytes;
        std::memcpy(expected.data()+1+offset,linear.data()+1+y*pitch+x*Bytes,Bytes);
    }
    transfer_swizzled<Bytes,true>(sw.data()+1,linear.data()+1,w,h,pitch);
    if(sw!=expected)return 1;
    std::vector<uint8_t> restored(linear.size(),0xA5);
    transfer_swizzled<Bytes,false>(restored.data()+1,sw.data()+1,w,h,pitch);
    if(restored!=linear)return 1;
    unsigned left=w/3,top=h/3,right=w-w/4,bottom=h-h/4;
    std::fill(sw.begin(),sw.end(),0x5A);std::fill(expected.begin(),expected.end(),0x5A);
    for(unsigned y=top;y<bottom;++y)for(unsigned x=left;x<right;++x) {
        size_t offset=(swizzle_deposit(x,mx)|swizzle_deposit(y,my))*Bytes;
        std::memcpy(expected.data()+1+offset,linear.data()+1+y*pitch+x*Bytes,Bytes);
    }
    transfer_swizzled_region<Bytes,true>(sw.data()+1,linear.data()+1,w,h,pitch,left,top,right,bottom);
    return sw!=expected;
}
int main(int argc,char **) {
    int failed=0;
    for(unsigned w=1;w<=1024;w*=2)for(unsigned h=1;h<=1024;h*=2)
        failed+=check<2>(w,h)+check<4>(w,h);
    if(argc>1) {
        constexpr unsigned w=256,h=256,repeats=2000;
        std::vector<uint8_t> a(w*h*4,123),b(a.size());
        XboxSwizzleLayout layout;xbox_swizzle_layout(&layout,w,h);
        auto begin=std::chrono::steady_clock::now();
        for(unsigned n=0;n<repeats;++n) {
            a[0]=uint8_t(n);
            for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x)
                std::memcpy(b.data()+xbox_swizzle_prepared(&layout,x,y)*4,a.data()+(y*w+x)*4,4);
        }
        auto middle=std::chrono::steady_clock::now();
        unsigned checksum=b[0];
        for(unsigned n=0;n<repeats;++n){a[0]=uint8_t(n);transfer_swizzled<4,true>(b.data(),a.data(),w,h,w*4);}
        auto end=std::chrono::steady_clock::now();checksum+=b[0];
        std::printf("2000 256x256 transfers: address %.6f s walk %.6f s checksum %u\n",
            std::chrono::duration<double>(middle-begin).count(),std::chrono::duration<double>(end-middle).count(),checksum);
    }
    std::printf("surface transfer: %d failures\n",failed);return failed?1:0;
}
