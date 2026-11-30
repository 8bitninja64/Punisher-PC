/* Offline candidate: only model-view/inverse-model-view register storage.
 * No software methods, constants, composite matrix, geometry or fences.
 * Return zero without side effects when the entire span is not eligible. */
unsigned probe_register_span(unsigned subch,unsigned method,const uint32_t *words,unsigned count) {
    if(subch || !words || !count || (method&3) || method<0x480 || method>=0x680 ||
       count>(0x680-method)/4 || s_ftrace || gpu_verbose())return 0;
    /* Retain initialization and the pre-mutation queued-work drain. Subsequent
     * plain register stores cannot enqueue work or invoke a title callback. */
    nv2a_pb_exec_method(0,method,words[0]);
    for(unsigned i=1;i<count;++i) {
        uint32_t m=method+i*4, value=words[i];
        s_reg[m/4]=value;
        note_unhandled(m,value); /* Keep the existing diagnostic accounting. */
    }
    return count;
}
uint32_t probe_register_snapshot(uint32_t *out) {
    memcpy(out,s_reg,sizeof s_reg);return s_gpu.unhandled_total;
}
