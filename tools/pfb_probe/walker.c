/* Actual command walker; synthetic execution only. No GPU or game asset claim. */
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t memory[4*1024*1024];
static volatile uint32_t get_register;
static unsigned delivered,acks,stale_get,pending,pending_at,waits[8192],wait_count,wait_overflow;
static uint64_t digest=14695981039346656037ull;
static volatile uint32_t work;
ptrdiff_t xbox_GetMemoryOffset(void){return (ptrdiff_t)memory-(ptrdiff_t)0x80000000u;}
volatile uint32_t *xbox_Nv2aRegPtr(uint32_t at){return at==0x800044?&get_register:NULL;}
void nv2a_pb_exec_method(uint32_t sub,uint32_t method,uint32_t param){
    ++delivered;digest=(digest^sub^((uint64_t)method<<32)^param^get_register)*1099511628211ull;
    if(!pending){pending=1;pending_at=delivered;}
    for(unsigned n=0;n<32;++n)work=work*1664525u+param+1013904223u;
}
int nv2a_pb_exec_constant_word(uint32_t m,uint32_t p){(void)m;(void)p;return 0;}
void nv2a_pb_exec_submit(void){}
void nv2a_pb_exec_report(void){}
void nv2a_pb_exec_walk_begin(void){}
void xbox_Nv2aAckBusyBits(void);
#include "walker.inc"
void xbox_Nv2aAckBusyBits(void){
    ++acks;if(get_register!=s_get)++stale_get;
    if(pending){if(wait_count<8192)waits[wait_count++]=delivered-pending_at;else wait_overflow=1;pending=0;}
}
static void word(unsigned at,uint32_t v){memcpy(memory+at,&v,4);}
static int compare(const void*a,const void*b){unsigned x=*(const unsigned*)a,y=*(const unsigned*)b;return x>y?1:x<y?-1:0;}
int main(int argc,char**argv){
    unsigned count=argc==2?(unsigned)atoi(argv[1]):1;if(count!=1&&count!=2047)return 2;
    _putenv_s("RECOMP_PB_WALK","dma");s_scan_enabled=0;s_exec_enabled=1;
    unsigned at=0x1000,packets=count==1?65536:128;
    for(unsigned n=0;n<packets;++n){word(at,(count<<18)|0x40000100u);at+=4;for(unsigned i=0;i<count;++i){word(at,n*977u+i);at+=4;}}
    get_register=0x1000;nv2a_pb_resync(get_register);LARGE_INTEGER f,a,b;QueryPerformanceFrequency(&f);QueryPerformanceCounter(&a);
    unsigned walks=0;do{xbox_Nv2aAckBusyBits();nv2a_pb_scan(at);if(++walks>100)return 3;}while(get_register!=at);
    xbox_Nv2aAckBusyBits();QueryPerformanceCounter(&b);qsort(waits,wait_count,sizeof waits[0],compare);
    printf("{\"header_mask\":%u,\"parameter_ack\":%u,\"packet_words\":%u,\"delivered\":%u,\"get\":%u,\"put\":%u,\"digest\":\"%016llx\",\"acks\":%u,\"stale_get_acks\":%u,\"wait_count\":%u,\"p95_wait_delivered_words\":%u,\"max_wait_delivered_words\":%u,\"wall_ms\":%.6f}\n",PFB_HEADER_MASK,PFB_PARAMETER_ACK,count,delivered,get_register,at,digest,acks,stale_get,wait_count,waits[(wait_count-1)*95/100],waits[wait_count-1],(b.QuadPart-a.QuadPart)*1000.0/f.QuadPart);
    return !wait_overflow&&delivered==packets*count&&get_register==at?0:4;
}
