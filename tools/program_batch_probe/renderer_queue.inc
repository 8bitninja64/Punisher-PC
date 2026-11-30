    bool queue_indexed_program(const Nv2aSurface &s,const Nv2aBatch &b,const Nv2aProgramBatch &raw,Program &program){
        const unsigned input_count=raw.indices?raw.vertex_count:raw.count;
        if(!queued.empty()||(active_raw&&(active_program!=&program||
            std::memcmp(owned_raw.scale,raw.scale,16)||std::memcmp(owned_raw.legacy,raw.legacy,16)||
            owned_inputs.size()/13+input_count>65536||owned_indices.size()+raw.count>65532||
            (program_states.size()/768>=program_batch_limit&&std::memcmp(program_states.data()+program_states.size()-768,raw.constants,3072)))))flush();
        // Includes target ownership, texture bytes/palettes and all pixel state.
        // It can flush; do not append any new owned data until validation ends.
        draw(s,b,true);
        if(!active_raw){program_states.clear();owned_raw=raw;owned_raw.program=nullptr;owned_raw.inputs=nullptr;owned_raw.compact_inputs=nullptr;owned_raw.constants=owned_constants;}
        else ++program_batch_appends;
        const float *constants=&raw.constants[0][0];
        if(program_states.empty()||std::memcmp(program_states.data()+program_states.size()-768,constants,3072))program_states.insert(program_states.end(),constants,constants+768);
        uint32_t state=uint32_t(program_states.size()/768-1),base=uint32_t(owned_inputs.size()/13);
        if(program_batch_broken)state=0;
        size_t start=owned_inputs.size();owned_inputs.resize(start+size_t(input_count)*13);
        for(unsigned v=0;v<input_count;++v){float *dst=owned_inputs.data()+start+size_t(v)*13;
            if(raw.compact_inputs)std::memcpy(dst,raw.compact_inputs+size_t(v)*12,48);
            else for(unsigned a=0;a<3;++a)std::memcpy(dst+a*4,raw.inputs[v][a],16);
            std::memcpy(dst+12,&state,4);}
        for(unsigned i=0;i<raw.count;++i)owned_indices.push_back(base+(raw.indices?raw.indices[i]:i));
        owned_raw.indices=owned_indices.data();owned_raw.count=UINT(owned_indices.size());owned_raw.vertex_count=UINT(owned_inputs.size()/13);
        active_program=&program;active_raw=&owned_raw;++resident_draws;resident_vertices+=raw.count;return true;
    }
