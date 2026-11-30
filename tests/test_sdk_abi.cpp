// Exercises the real SDK argument bridge, without game execution or graphics.
#include "xdk/hle.h"
#include <cstdio>
#include <stdexcept>
#include <array>

static_assert(SYM(D3D_Device) && SYM(D3D_pDevice) && SYM(D3D_DirtyFlags));
static_assert(SYM(D3D_DeferredTextureState) && SYM(D3D_RenderState) && SYM(D3D_Streams));
static_assert(SYM(D3D_SimpleRenderStateEncode) && SYM(D3D_IndexData));
static_assert(HAS(D3DResource_BlockUntilNotBusy) && !HAS(D3DResource_IsBusy));

namespace kernel { uint8_t* g_base; }
[[noreturn]] void x86_trap(X86Context&, uint32_t, const char* why) { throw std::runtime_error(why); }
static void require(bool condition) { if (!condition) throw std::runtime_error("ABI probe mismatch"); }
static uint32_t sent_fn, sent_count, sent_value, sent_eax, sent_ecx;
uint32_t kernel::CallGuest(X86Context& ctx, uint32_t fn, const uint32_t* args, size_t count) {
    sent_fn=fn; sent_count=uint32_t(count); sent_value=count ? args[0] : 0;
    sent_eax=ctx.eax; sent_ecx=ctx.ecx;
    ctx.eax=ctx.ebx=ctx.ecx=ctx.edx=ctx.esi=ctx.edi=ctx.ebp=0;
    return 0x98765432;
}

HLE_STDCALL(Direct3D_CreateDevice, 6) { return a[3] ^ a[4] ^ a[5]; }
HLE_STDCALL(D3DDevice_SetRenderTargetFast, 3) { return a[0] ^ a[1]; }
HLE_STDCALL(D3DDevice_DrawVertices, 3) { return a[0] ^ a[1] ^ a[2]; }
HLE_STDCALL(D3DDevice_SetTransform, 2) { return a[0] ^ a[1]; }
// Logical argument order matters even though the upstream allocator currently
// ignores both values. Use an asymmetric result so a swapped map fails.
HLE_STDCALL(D3D_MakeRequestedSpace, 2) { return (a[0] << 16) | a[1]; }

int main() {
    try {
        alignas(16) std::array<uint8_t, 256> memory{};
        kernel::g_base=memory.data();
        X86Context ctx{};
        ctx.eax=0x11; ctx.ecx=0x22; ctx.edx=0x33; ctx.ebx=0x44;
        ctx.esi=0x55; ctx.edi=0x66; ctx.ebp=0x77; ctx.esp=64;
        const X86Context seed=ctx;
        kernel::W32(68, 0x88); kernel::W32(72, 0x99);
        unsigned rows=0, eliminated=0;
        for (const auto& row : hle::kRows) {
            if (row.name.empty()) continue;
            ++rows; unsigned slot=0;
            for (int i=0;i<row.map.n;++i) {
                const auto loc=row.map.loc[i];
                if (loc==hle::unused) {
                    bool trapped=false;
                    try { (void)hle::Read(ctx,row.map,i); } catch (const std::runtime_error&) { trapped=true; }
                    require(trapped); ++eliminated;
                } else if (loc==hle::stack) require(hle::Read(ctx,row.map,i)==(slot++ ? 0x99u : 0x88u));
                else require(hle::Read(ctx,row.map,i)==ctx.*hle::kReg[loc]);
            }
            require(slot==row.map.pops);
        }
        require(rows==20 && eliminated==4);
        GUEST(Direct3D_CreateDevice)(ctx,memory.data());
        require(ctx.eax==(0x11^0x88^0x22) && ctx.esp==72 && ctx.ecx==seed.ecx);
        ctx=seed; GUEST(D3DDevice_SetRenderTargetFast)(ctx,memory.data());
        require(ctx.eax==(0x88^0x44) && ctx.esp==72 && ctx.ebx==seed.ebx);
        ctx=seed; GUEST(D3DDevice_DrawVertices)(ctx,memory.data());
        require(ctx.eax==(0x88^0x22^0x11) && ctx.esp==72);
        ctx=seed; GUEST(D3DDevice_SetTransform)(ctx,memory.data());
        require(ctx.eax==(0x11^0x33) && ctx.esp==68);
        ctx=seed; GUEST(D3D_MakeRequestedSpace)(ctx,memory.data());
        require(ctx.eax==0x00880011 && ctx.esp==72 && ctx.ecx==seed.ecx);
        ctx=seed;
        require(hle::Call(ctx,0x322e00,hle::Find("D3D_MakeRequestedSpace"),{0x80,0x100})==0x98765432);
        require(sent_fn==0x322e00 && sent_count==1 && sent_value==0x80 && sent_eax==0x100);
        require(std::memcmp(&ctx,&seed,sizeof(ctx))==0);
        ctx=seed;
        auto map=hle::Find("Direct3D_CreateDevice");
        require(hle::Call(ctx,0x1234,map,{0xdead,0xbeef,0xbad,0x40,0x1000,0x2000})==0x98765432);
        require(sent_fn==0x1234 && sent_count==1 && sent_value==0x1000 && sent_eax==0x40 && sent_ecx==0x2000);
        require(std::memcmp(&ctx,&seed,sizeof(ctx))==0);
        bool trapped=false;
        try { hle::Call(ctx,0x1234,map,{1,2}); } catch (const std::runtime_error&) { trapped=true; }
        require(trapped);
        std::puts("20 ABI maps, 4 eliminated-slot traps, real wrappers/stack cleanup, ordered allocation arguments and reverse calls: PASS");
    } catch (const std::exception& e) { std::fprintf(stderr,"%s\n",e.what()); return 1; }
}
