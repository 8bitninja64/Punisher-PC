        // Append to the renderer's EXISTING owned queue, after its usual
        // target/texture validation. Never hold invisible work in the executor.
        if(probe_fixed_append_enabled&&fixed.indices&&fixed.vertex_count&&active_raw&&active_program==&fixed_program&&
           !std::memcmp(owned_constants,fixed.constants,NV2A_FIXED_CONSTANTS*16)&&
           !std::memcmp(owned_raw.scale,fixed.scale,16)&&!std::memcmp(owned_raw.legacy,fixed.legacy,16)&&
           owned_inputs.size()/36+fixed.vertex_count<=65536&&owned_indices.size()+fixed.count<=65532) {
            draw(s,b,true); // May flush on state, target, texture or alias changes.
            if(active_raw&&active_program==&fixed_program){
                UINT base=UINT(owned_inputs.size()/36);
                const float *first=&fixed.inputs[0][0][0];
                owned_inputs.insert(owned_inputs.end(),first,first+size_t(fixed.vertex_count)*36);
                for(unsigned i=0;i<fixed.count;++i)owned_indices.push_back(base+fixed.indices[i]);
                owned_raw.indices=owned_indices.data();owned_raw.count=UINT(owned_indices.size());
                owned_raw.vertex_count=UINT(owned_inputs.size()/36);
                ++resident_compact_draws;resident_input_bytes+=uint64_t(fixed.vertex_count)*144;
                resident_full_input_bytes+=uint64_t(fixed.vertex_count)*256;++resident_draws;resident_vertices+=fixed.count;
                ++fixed_draws;fixed_vertices+=fixed.vertex_count;++probe_fixed_append_hits;return true;
            }
        }
