/* Program bytes are CPU-owned; the existing callback consumes the pointer
 * synchronously just as it consumed the former stack export. No guest cache. */
uint32_t probe_program_descriptor(const uint32_t **program,float constants[192][4],uint32_t *mask) {
    static uint32_t count,input_mask;
    if(s_cxt_write || s_start_slot>=NV2A_VSH_SLOTS)return 0;
    if(probe_descriptor_dirty) {
        count=0;input_mask=0;
        for(uint32_t slot=s_start_slot;slot<NV2A_VSH_SLOTS;++slot) {
            const uint32_t *ins=s_program[slot];
            if(((ins[2]>>26)&3)==2 || ((ins[2]>>11)&3)==2 || ((ins[3]>>28)&3)==2)
                input_mask|=1u<<((ins[1]>>9)&15);
            if(ins[3]&1u){count=slot-s_start_slot+1;break;}
        }
        probe_descriptor_dirty=0;
    }
    if(!count)return 0;
    *program=&s_program[s_start_slot][0];*mask=input_mask;
    memcpy(constants,s_const,sizeof s_const);return count;
}
