            if(active_program==&indexed_fixed_program){
                if(indexed_states.empty()||indexed_states.size()>60*68*4)stop("indexed fixed state capacity");
                if(!indexed_state_buffer){D3D11_BUFFER_DESC desc{};desc.ByteWidth=60*68*16;
                    desc.Usage=D3D11_USAGE_DYNAMIC;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
                    checked(device->CreateBuffer(&desc,nullptr,&indexed_state_buffer),"indexed fixed state buffer");}
                D3D11_MAPPED_SUBRESOURCE map{};checked(context->Map(indexed_state_buffer.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&map),"indexed fixed state upload");
                std::memcpy(map.pData,indexed_states.data(),indexed_states.size()*4);context->Unmap(indexed_state_buffer.Get(),0);
                ++indexed_fixed_flushes;indexed_fixed_state_bytes+=indexed_states.size()*4;
            }else upload_constant(program_constants.Get(),raw.constants,program_constant_snapshot,program_constant_valid);
