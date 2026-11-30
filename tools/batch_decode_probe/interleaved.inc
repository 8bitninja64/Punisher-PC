/* Same-process per-workload alternating control/candidate. Longer intervals
 * and adjacent controls expose drift hidden by whole-process median totals. */
extern void probe_set_decode(int);
static void interleaved(void){
    LARGE_INTEGER frequency,start,end;QueryPerformanceFrequency(&frequency);
    const unsigned masks[]={7,0xA5A5,0xFFFF};
    const unsigned sizes[]={4,16,512},counts[]={9,48,1536};
    layout7();bench_mode=1;capability(1);
    for(unsigned size=0;size<3;++size)for(unsigned workload=0;workload<3;++workload){
        unsigned iterations=size<2?200000:10000;
        program(masks[workload]);
        for(unsigned pair=0;pair<3;++pair)for(unsigned order=0;order<2;++order){
            unsigned enabled=order^(pair&1);probe_set_decode(enabled);
            for(unsigned i=0;i<100;++i)submit(5,counts[size],sizes[size]);
            unsigned before=calls;transport_bytes=0;QueryPerformanceCounter(&start);
            for(unsigned i=0;i<iterations;++i)submit(5,counts[size],sizes[size]);
            QueryPerformanceCounter(&end);CHECK(calls==before+iterations);
            printf("[BATCH] {\"mask\":%u,\"vertices\":%u,\"pair\":%u,\"enabled\":%u,\"batches\":%u,\"ms\":%.6f,\"digest\":\"%016llX\"}\n",
                mask,sizes[size],pair,enabled,iterations,(end.QuadPart-start.QuadPart)*1000.0/frequency.QuadPart,
                (unsigned long long)hash_bytes(transport,sizes[size]*(mask==0xFFFF?64:mask_lanes(mask)*4)*sizeof(float)));
        }
    }
}
