    bool queue_indexed_fixed(const Nv2aSurface &s,const Nv2aBatch &b,const Nv2aFixedBatch &fixed,Program &program){
        if(!fixed.indices)return false;
        if(!queued.empty()||(active_raw&&(active_program!=&program||
            std::memcmp(owned_raw.scale,fixed.scale,16)||std::memcmp(owned_raw.legacy,fixed.legacy,16)||
            owned_inputs.size()/36+fixed.vertex_count>65536||owned_indices.size()+fixed.count>65532||
            (indexed_states.size()==60*68*4&&std::memcmp(indexed_states.data()+indexed_states.size()-68*4,fixed.constants,68*16)))))flush();
        // Preserve all normal target/texture/mutation and pixel-state checks.
        draw(s,b,true);
        bool appended=active_raw!=nullptr;
        if(!active_raw){
            indexed_states.clear();owned_raw={};
            std::memset(owned_constants,0,sizeof owned_constants);
            owned_raw.constants=owned_constants;owned_raw.input_mask=0x1ff;
            std::memcpy(owned_raw.scale,fixed.scale,16);std::memcpy(owned_raw.legacy,fixed.legacy,16);
        }
        if(indexed_states.empty()||std::memcmp(indexed_states.data()+indexed_states.size()-68*4,fixed.constants,68*16)){
            const float *state=&fixed.constants[0][0];indexed_states.insert(indexed_states.end(),state,state+68*4);
        }
        uint32_t state_index=uint32_t(indexed_states.size()/(68*4)-1),base=uint32_t(owned_inputs.size()/36);
        if(indexed_fixed_broken)state_index=0; // Deliberately wrong fixture control.
        const float *first=&fixed.inputs[0][0][0];owned_inputs.insert(owned_inputs.end(),first,first+size_t(fixed.vertex_count)*36);
        // flags.y is unused by the original fixed shader. Mutate ONLY owned data.
        for(unsigned v=0;v<fixed.vertex_count;++v)std::memcpy(&owned_inputs[(base+v)*36+33],&state_index,4);
        for(unsigned i=0;i<fixed.count;++i)owned_indices.push_back(base+fixed.indices[i]);
        owned_raw.indices=owned_indices.data();owned_raw.count=UINT(owned_indices.size());owned_raw.vertex_count=UINT(owned_inputs.size()/36);
        active_raw=&owned_raw;active_program=&program;
        ++resident_compact_draws;resident_input_bytes+=uint64_t(fixed.vertex_count)*144;
        resident_full_input_bytes+=uint64_t(fixed.vertex_count)*256;++resident_draws;resident_vertices+=fixed.count;
        ++fixed_draws;fixed_vertices+=fixed.vertex_count;probe_fixed_append_hits+=appended;return true;
    }
