#ifndef PUNISHER_NV2A_PROFILE_H
#define PUNISHER_NV2A_PROFILE_H
/* Optional wall-time accounting on the single GPU command worker. */
static uint64_t profile_ns[4], profile_calls[4];
static uint64_t gpu_profile_begin(void)
{
    static int enabled = -1;
    if (enabled < 0) enabled = getenv("RECOMP_GPU_PROFILE") != NULL;
    return enabled ? xbox_HostNowNs() : 0;
}
static void gpu_profile_end(unsigned kind, uint64_t begin)
{
    if (!begin) return;
    profile_ns[kind] += xbox_HostNowNs() - begin;
    profile_calls[kind]++;
}
static void gpu_profile_report(void)
{
    if (!profile_calls[0]) return;
    fprintf(stderr, "[GPU PROFILE] batch %.3f ms (%llu calls), raster %.3f ms (%llu flushes)\n",
        profile_ns[0]/1e6, (unsigned long long)profile_calls[0],
        profile_ns[1]/1e6, (unsigned long long)profile_calls[1]);
    fprintf(stderr, "[GPU TRANSFORM] program %.3f ms (%llu batches), fixed %.3f ms (%llu batches)\n",
        profile_ns[2]/1e6, (unsigned long long)profile_calls[2],
        profile_ns[3]/1e6, (unsigned long long)profile_calls[3]);
    for(unsigned i=0;i<4;++i)profile_ns[i]=profile_calls[i]=0;
}
#endif
