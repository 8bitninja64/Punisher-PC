/* Actual decoder/walker, private distance helper; deliberately synthetic peers.
 * This audits prerequisites. It does not acknowledge a real PFB request. */
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t memory[0x20000];
static volatile uint32_t get_register;
static unsigned checks,failures,delivered,max_lag,stale_callbacks,reset_on_submit;
static unsigned wakeups,patch_trigger,patch_address,delayed_patch;
static HANDLE submit_ready,reset_done;
#define CHECK(x) do{++checks;if(!(x)){++failures;if(failures<12)printf("FAIL %u %s\n",__LINE__,#x);}}while(0)
ptrdiff_t xbox_GetMemoryOffset(void){return (ptrdiff_t)memory-(ptrdiff_t)0x80000000u;}
volatile uint32_t *xbox_Nv2aRegPtr(uint32_t at){return at==0x800044?&get_register:NULL;}
void nv2a_pb_exec_method(uint32_t,unsigned,uint32_t);
int nv2a_pb_exec_constant_word(uint32_t m,uint32_t p){(void)m;(void)p;return 0;}
unsigned nv2a_pb_exec_register_span(unsigned sub,unsigned method,const uint32_t *p,unsigned n){(void)sub;(void)method;(void)p;(void)n;return 0;}
unsigned nv2a_pb_exec_run(unsigned s,unsigned m,int ni,const uint32_t *p,unsigned n){(void)s;(void)m;(void)ni;(void)p;(void)n;return 0;}
void nv2a_pb_exec_submit(void){if(reset_on_submit){CHECK(SetEvent(submit_ready));CHECK(WaitForSingleObject(reset_done,2000)==WAIT_OBJECT_0);}}
void nv2a_pb_exec_report(void){}
void nv2a_pb_exec_walk_begin(void){}
void xbox_Nv2aAckBusyBits(void){}
void punisher_pfb_service_scope(int open){(void)open;} /* gate has separate real-thread fixtures */
#if PUBLICATION_CAS
#include "walker_candidate.inc"
#else
#include "walker_reference.inc"
#endif

static uint32_t context[256],eax,ecx,edx,esi,esp;
#define MEM32(address) context[(address)/4]
#define CMP_A(a,b) ((uint32_t)(a)>(uint32_t)(b))
#define SET_LO8(reg,value) ((reg)=((reg)&~255u)|((value)&255u))
#include "guest.inc"
static uint32_t distance(uint32_t get,uint32_t fence,uint32_t cursor,uint32_t ring_bytes){
    esi=0x100;esp=0x200;eax=get;context[0x100/4]=cursor;context[0x144/4]=ring_bytes;
    context[0x204/4]=0x300;context[0x304/4]=fence;sub_00322A70();CHECK(esp==0x208);return eax;
}
static void word(unsigned at,uint32_t value){memcpy(memory+at,&value,4);}
void nv2a_pb_exec_method(uint32_t sub,unsigned method,uint32_t value){
    (void)sub;unsigned consumed=s_get+4,lag=consumed-get_register;
    ++delivered;if(lag)++stale_callbacks;if(lag>max_lag)max_lag=lag;
    CHECK(lag<=8192);
    for(unsigned ring=0x10000;ring<=0x20000;ring*=2){
        const unsigned gaps[]={0x1FFC,0x2000,0x23FC,0x2400,0x2404};
        for(unsigned i=0;i<sizeof(gaps)/sizeof(gaps[0]);++i){
            unsigned position=(get_register+ring-0x1800)%ring;
            unsigned future=(position+gaps[i])%ring,cursor=(future+128)%ring;
            unsigned delta=distance(0x80000000+position,0x80000000+future,0x80000000+cursor,ring);
            CHECK(delta==gaps[i]);
            /* The actual first admission needs >=0x2400; recheck requires
             * >=0x2000. Patch DWORDs begin16 bytes beyond the fence address. */
            if(delta>=0x2400)CHECK(delta+16>lag);
            if(delta>=0x2000)CHECK(delta+16>lag);
        }
    }
    if(method==0x100 && value==5)++wakeups;
    if(patch_trigger && delivered==patch_trigger){
        CHECK(delayed_patch ? patch_address<consumed : patch_address>consumed);
        word(patch_address,0x40100);word(patch_address+4,5);
    }
}
static void reset(unsigned at){get_register=at;nv2a_pb_resync(at);delivered=0;reset_on_submit=0;patch_trigger=0;wakeups=0;delayed_patch=0;}
static DWORD WINAPI reset_peer(void *ignored){
    (void)ignored;
    if(WaitForSingleObject(submit_ready,2000)!=WAIT_OBJECT_0)return 1;
    InterlockedExchange((volatile LONG *)&get_register,0x18000);
    return SetEvent(reset_done)?0:2;
}
int main(void){
    _putenv_s("RECOMP_PB_WALK","dma");s_exec_enabled=1;s_scan_enabled=0;
    _putenv_s("PUNISHER_PFB_SERVICE",PUBLICATION_CAS?"1":"0");
    const unsigned lengths[]={1,2,63,64,65,511,2047};
    for(unsigned i=0;i<sizeof(lengths)/sizeof(lengths[0]);++i){
        unsigned n=lengths[i],at=0x1000;reset(at);word(at,(n<<18)|0x40000100u);
        for(unsigned j=0;j<n;++j)word(at+4+j*4,0x10000+j);
        /* Partial PUT must retain the exact pending packet rather than turn
         * the next parameter into a header. */
        unsigned first=n/2;nv2a_pb_scan(at+4+first*4);CHECK(delivered==first);
        nv2a_pb_scan(at+4+n*4);CHECK(delivered==n && get_register==at+4+n*4);
    }
    /* Full max-size packet obtains the unpartitioned lag bound. */
    reset(0x1000);word(0x1000,(2047u<<18)|0x40000100u);
    for(unsigned i=0;i<2047;++i)word(0x1004+i*4,0x10000+i);
    nv2a_pb_scan(0x3000);CHECK(delivered==2047 && max_lag==8192);
    /* Simulated guest edits a future NOP header at an admitted distance while
     * the first packet executes. The real walker must see the changed word. */
    reset(0x1000);patch_trigger=64;patch_address=0x3418;
    for(unsigned at=0x3000;at<=patch_address;at+=8){word(at,0x40100);word(at+4,0);}
    nv2a_pb_scan(patch_address+8);CHECK(wakeups==1);
    /* A valid distance observation is not an atomic patch transaction. Model
     * a guest delayed after observing the first packet, while the walker runs
     * past the proposed patch. Even packet-local GET publication cannot make
     * that later write execute retroactively. This is an adversarial schedule,
     * not a claim that the real guest handshake permits this interleaving. */
    reset(0x1000);patch_address=0x3418;delayed_patch=1;
    CHECK(distance(0x80001000,0x80003400,0x80008000,0x10000)==0x2400);
    for(unsigned at=0x3000;at<=0x3420;at+=8){word(at,0x40100);word(at+4,0);}
    patch_trigger=2047+(0x3420-0x3000)/8+1;
    nv2a_pb_scan(0x3428);
    CHECK(delivered==patch_trigger && wakeups==0);
    CHECK(*(uint32_t *)(memory+patch_address+4)==5);
    /* Counterexample: an external GET reset inside the blocking end-submit
     * callback is overwritten by the unchanged walk's final publication. */
    unsigned preserved=0;
    submit_ready=CreateEvent(NULL,FALSE,FALSE,NULL);reset_done=CreateEvent(NULL,FALSE,FALSE,NULL);CHECK(submit_ready&&reset_done);
    for(unsigned trial=0;trial<64;++trial){
        reset(0x1000);word(0x1000,0x40100);word(0x1004,0);reset_on_submit=1;
        HANDLE peer=CreateThread(NULL,0,reset_peer,NULL,0,NULL);CHECK(peer!=NULL);
        nv2a_pb_scan(0x1008);CHECK(WaitForSingleObject(peer,2000)==WAIT_OBJECT_0);
        DWORD code=99;CHECK(GetExitCodeThread(peer,&code)&&code==0);CloseHandle(peer);
        preserved+=get_register==0x18000;
        CHECK(get_register==(PUBLICATION_CAS?0x18000:0x1008));
        if(PUBLICATION_CAS){
            CHECK(s_get==0x18000 && s_pub==0x18000 && !s_pend_left && !s_in_call);
            reset_on_submit=0;word(0x18000,0x40100);word(0x18004,5);
            nv2a_pb_scan(0x18008);CHECK(delivered==2 && wakeups==1 && get_register==0x18008);
        }
    }
    CloseHandle(submit_ready);CloseHandle(reset_done);
    /* Negative model: if publication lags across multiple packets, the same
     * >=0x2400 rule no longer protects an already consumed patch location. */
    unsigned unsafe_lag=0x3000,guarded_distance=distance(0x80001000,0x80003400,0x80008000,0x10000);
    CHECK(guarded_distance==0x2400 && guarded_distance+16<unsafe_lag);
    printf("{\"candidate\":%u,\"checks\":%u,\"failures\":%u,\"max_packet_lag\":%u,\"stale_callback_observations\":%u,\"future_patch_seen\":true,\"resets_preserved\":%u,\"reset_trials\":64,\"multi_packet_lag_negative\":true}\n",PUBLICATION_CAS,checks,failures,max_lag,stale_callbacks,preserved);
    return failures?1:0;
}
