"""Generate the two-stage (decode/prepare + submit/complete) D3D11 renderer.

Usage: python tools/two_stage_submit/prepare_renderer.py <base_renderer.cpp> <out_renderer.cpp>

The base is the playable candidate renderer (for example
private/test_evidence/clock_conversion_native_01/renderer.candidate). Every edit
is anchored exactly once; a changed base fails loudly instead of producing a
silently different renderer. See docs/FRAME_RATE_ARCHITECTURE.md and
docs/TWO_STAGE_SUBMIT.md.

Runtime selection (default unchanged):
  PUNISHER_SUBMIT_THREAD unset/0  inline: every packet executes immediately on the
                                  calling thread, in exactly the legacy order.
  PUNISHER_SUBMIT_THREAD=1        packets go to a dedicated submit thread that
                                  owns the D3D11 immediate context between
                                  barriers.
  PUNISHER_SUBMIT_QUEUE_DEPTH=N   bound on packets in flight (default 128);
                                  1 waits for each packet (serial reference).
"""
from pathlib import Path
import sys

base, out = Path(sys.argv[1]), Path(sys.argv[2])
s = base.read_text()


def patch(a, b):
    global s
    assert s.count(a) == 1, a
    s = s.replace(a, b)


def between(start, end):
    i = s.index(start)
    j = s.index(end, i)
    assert s.count(start) == 1
    return i, j


patch('#include <map>\n', '#include <atomic>\n#include <condition_variable>\n#include <deque>\n#include <intrin.h>\n#include <map>\n')
patch('#include <string>\n#include <vector>\nextern "C" {', '#include <string>\n#include <thread>\n#include <vector>\nextern "C" {')
patch('#include "gpu_timestamps.h"\n', '#include "gpu_timestamps.h"\n#include "draw_packet.h"\n')
patch('''struct DrawState {
    Nv2aSurface surface{};Nv2aRenderState state{};Nv2aCombiner combiner{};
    Nv2aTexture textures[4]{};uint32_t use_rc=0,textured=0,clip_plane=0,fog=0;
};
''', 'using DrawState=Nv2aDrawState; // the packet header owns the decoded state layout'+chr(10))

# ---------------------------------------------------------------- queue state
patch('class Renderer {\n    RenderDocCapture capture;\n', r'''class Renderer {
    RenderDocCapture capture;
    // ---- Two-stage pipeline: packets from decode/prepare to submit/complete.
    // The prepare side (callbacks, fault/host-I/O observers; all serialized by
    // the renderer lock) owns guest-visible bookkeeping and never touches the
    // immediate context except after barrier(). The submit side owns the
    // context, bound state, upload cursors and state-object caches.
    struct SubmitOp {
        enum Kind : uint8_t {Draw,Update,Copy,ClearDepth} kind=Draw;
        draw_packet::PreparedDraw draw;
        ComPtr<ID3D11RenderTargetView> rtv;ComPtr<ID3D11DepthStencilView> dsv;
        ComPtr<ID3D11ShaderResourceView> views[4];ComPtr<ID3D11SamplerState> samplers[4];
        ComPtr<ID3D11VertexShader> program_shader;ComPtr<ID3D11InputLayout> program_layout;
        ComPtr<ID3D11Query> query;
        ComPtr<ID3D11Resource> destination,source;
        UINT subresources=0,row_pitch=0;size_t subresource_bytes=0;D3D11_BOX box{};
        bool late_decode=false;Nv2aTexture late_texture{};size_t late_stride=0; // negative control only
        std::vector<uint8_t> bytes;
        void recycle() {
            draw.recycle(size_t(4)<<20);rtv.Reset();dsv.Reset();
            for(auto &v:views)v.Reset();for(auto &v:samplers)v.Reset();
            program_shader.Reset();program_layout.Reset();query.Reset();destination.Reset();source.Reset();
            late_decode=false;
            if(bytes.capacity()>(size_t(4)<<20))std::vector<uint8_t>().swap(bytes);else bytes.clear();
        }
    };
    enum BarrierReason {BarrierReadback,BarrierZpass,BarrierSync,BarrierProbe,BarrierCapture,BarrierShutdown,BarrierCount};
    bool submit_threaded=false;
    uint64_t submit_depth=128;
    std::thread submit_thread;DWORD submit_thread_id=0;
    std::mutex submit_mutex;std::condition_variable submit_ready,submit_drained;
    std::deque<std::unique_ptr<SubmitOp>> submit_queue;
    std::vector<std::unique_ptr<SubmitOp>> submit_pool;
    bool submit_stopping=false,submit_sleeping=false,submit_reported=false;
    std::atomic<bool> drain_sleeping{false};
    std::atomic<uint64_t> submit_executed{0},submit_waiting{0};
    DWORD submit_test_delay_ms=std::getenv("PUNISHER_SUBMIT_TEST_DELAY_MS")?DWORD(std::atoi(std::getenv("PUNISHER_SUBMIT_TEST_DELAY_MS"))):0;
    // Negative controls for the test suite only (each must make tests fail):
    // skip barrier waits, or read sampled texels from guest memory at submit time.
    bool submit_test_no_barrier=std::getenv("PUNISHER_SUBMIT_TEST_NO_BARRIER")!=nullptr;
    bool submit_test_late_texture=std::getenv("PUNISHER_SUBMIT_TEST_LATE_TEXTURE")!=nullptr;
    uint64_t submit_enqueued=0,submit_ops=0,submit_draws=0,max_inflight=0,backpressure_waits=0;
    uint64_t barrier_counts[BarrierCount]{},barrier_waits[BarrierCount]{};
    double barrier_wait_ms=0,backpressure_ms=0;
    bool diagnostic_boundaries=std::getenv("PUNISHER_RENDERDOC_DLL")||std::getenv("PUNISHER_GPU_TIMESTAMPS")||
        std::getenv("PUNISHER_GPU_TIMESTAMP_TRIGGER");
    std::unique_ptr<SubmitOp> acquire_op(SubmitOp::Kind kind) {
        std::unique_ptr<SubmitOp> op;
        {std::lock_guard<std::mutex> lock(submit_mutex);
         if(!submit_pool.empty()){op=std::move(submit_pool.back());submit_pool.pop_back();}}
        if(!op)op=std::make_unique<SubmitOp>();
        op->kind=kind;return op;
    }
    void retire_op(std::unique_ptr<SubmitOp> op) {
        // Release references BEFORE the packet counts as executed: a barrier
        // returning must not race a late Release with direct context use.
        op->recycle();std::lock_guard<std::mutex> lock(submit_mutex);
        if(submit_pool.size()<64)submit_pool.push_back(std::move(op));
    }
    void wait_executed(uint64_t target) {
        for(unsigned spin=0;spin<4096;++spin){if(submit_executed.load()>=target)return;_mm_pause();}
        for(unsigned spin=0;spin<64;++spin){if(submit_executed.load()>=target)return;SwitchToThread();}
        std::unique_lock<std::mutex> lock(submit_mutex);drain_sleeping=true;
        submit_drained.wait(lock,[&]{return submit_executed.load()>=target;});drain_sleeping=false;
    }
    void push(std::unique_ptr<SubmitOp> op) {
        ++submit_ops;if(op->kind==SubmitOp::Draw)++submit_draws;
        if(!submit_threaded){execute(*op);retire_op(std::move(op));return;}
        if(submit_enqueued-submit_executed.load()>=submit_depth) {
            Timer timing(backpressure_ms,true);++backpressure_waits;wait_executed(submit_enqueued-submit_depth+1);
        }
        bool wake;
        {std::lock_guard<std::mutex> lock(submit_mutex);submit_queue.push_back(std::move(op));++submit_enqueued;
         submit_waiting.fetch_add(1);wake=submit_sleeping;}
        if(wake)submit_ready.notify_one();
        max_inflight=std::max<uint64_t>(max_inflight,submit_enqueued-submit_executed.load());
        if(submit_depth==1)wait_executed(submit_enqueued);
    }
    // Guest-observable point: every packet enqueued so far has been executed
    // on the context, and the caller may use the context directly until it
    // enqueues again. The existing synchronous completion/readback follows.
    void barrier(BarrierReason reason) {
        ++barrier_counts[reason];
        if(!submit_threaded||submit_executed.load()==submit_enqueued||submit_test_no_barrier)return;
        ++barrier_waits[reason];Timer timing(barrier_wait_ms,true);wait_executed(submit_enqueued);
    }
    void submit_loop() {
        for(;;) {
            std::unique_ptr<SubmitOp> op;
            for(unsigned spin=0;spin<2048&&!submit_waiting.load();++spin)_mm_pause();
            // Test control only: hold each packet so the prepare side runs ahead
            // and later guest/callback mutations land before execution.
            if(submit_test_delay_ms)Sleep(submit_test_delay_ms);
            {std::unique_lock<std::mutex> lock(submit_mutex);
             if(submit_queue.empty()&&!submit_stopping){submit_sleeping=true;
                 submit_ready.wait(lock,[&]{return !submit_queue.empty()||submit_stopping;});submit_sleeping=false;}
             if(submit_queue.empty())return;
             op=std::move(submit_queue.front());submit_queue.pop_front();submit_waiting.fetch_sub(1);}
            execute(*op);retire_op(std::move(op));
            submit_executed.fetch_add(1);
            if(drain_sleeping.load()){std::lock_guard<std::mutex> lock(submit_mutex);submit_drained.notify_all();}
        }
    }
    void start_submit() {
        const char *mode=std::getenv("PUNISHER_SUBMIT_THREAD");submit_threaded=mode&&mode[0]=='1';
        if(const char *depth=std::getenv("PUNISHER_SUBMIT_QUEUE_DEPTH")){
            submit_depth=std::strtoull(depth,nullptr,10);if(!submit_depth||submit_depth>4096)stop("submit queue depth");}
        if(submit_threaded){submit_thread=std::thread([this]{SetThreadDescription(GetCurrentThread(),L"D3D11 submit");submit_loop();});
            submit_thread_id=GetThreadId(submit_thread.native_handle());}
        std::fprintf(stderr,"[D3D11 SUBMIT] mode=%s depth=%llu\n",submit_threaded?"thread":"inline",submit_depth);
    }
    void report_submit() {
        std::fprintf(stderr,"[D3D11 SUBMIT] mode=%s depth=%llu ops=%llu draws=%llu max_inflight=%llu backpressure=%llu/%.3fms "
            "barriers(count/waited) readback=%llu/%llu zpass=%llu/%llu sync=%llu/%llu probe=%llu/%llu capture=%llu/%llu shutdown=%llu/%llu barrier_wait_ms=%.3f (cumulative)\n",
            submit_threaded?"thread":"inline",submit_depth,submit_ops,submit_draws,max_inflight,backpressure_waits,backpressure_ms,
            barrier_counts[0],barrier_waits[0],barrier_counts[1],barrier_waits[1],barrier_counts[2],barrier_waits[2],
            barrier_counts[3],barrier_waits[3],barrier_counts[4],barrier_waits[4],barrier_counts[5],barrier_waits[5],barrier_wait_ms);
    }
    void stop_submit() {
        if(!submit_reported){submit_reported=true;report_submit();}
        if(!submit_thread.joinable())return;
        barrier(BarrierShutdown);
        {std::lock_guard<std::mutex> lock(submit_mutex);submit_stopping=true;}
        submit_ready.notify_all();
        if(GetCurrentThreadId()==submit_thread_id)submit_thread.detach();else submit_thread.join();
        submit_threaded=false; // any later teardown work runs inline
    }
    void execute(SubmitOp &op) {
        switch(op.kind) {
        case SubmitOp::Draw:execute_draw(op);break;
        case SubmitOp::Update:
            if(op.late_decode)for(UINT face=0;face<op.subresources;++face){Nv2aTexture one=op.late_texture;one.offset+=UINT(op.late_stride*face);one.cube=0;
                nv2a_backend_decode_texture(&one,reinterpret_cast<uint32_t *>(op.bytes.data()+face*op.subresource_bytes));}
            for(UINT i=0;i<op.subresources;++i)context->UpdateSubresource(op.destination.Get(),i,nullptr,
                op.bytes.data()+i*op.subresource_bytes,op.row_pitch,0);
            break;
        case SubmitOp::Copy:
            context->CopySubresourceRegion(op.destination.Get(),0,op.box.left,op.box.top,0,op.source.Get(),0,&op.box);break;
        case SubmitOp::ClearDepth:
            context->ClearDepthStencilView(op.dsv.Get(),D3D11_CLEAR_DEPTH|D3D11_CLEAR_STENCIL,1,0);break;
        }
    }
''')

# ---------------------------------------------------------- resource updates
patch('''        std::vector<uint8_t> linear(size_t(t.width)*t.height*bpp);''',
      '''        auto op=acquire_op(SubmitOp::Update);auto &linear=op->bytes;linear.resize(size_t(t.width)*t.height*bpp);''')
patch('''        ++submitted_work;context->UpdateSubresource(t.texture.Get(),0,nullptr,linear.data(),t.width*bpp,0);
        size_t span=swizzled?linear.size():size_t(s.pitch)*t.height;''',
      '''        size_t linear_bytes=linear.size();
        op->destination=t.texture;op->subresources=1;op->row_pitch=t.width*bpp;op->subresource_bytes=linear_bytes;
        ++submitted_work;push(std::move(op));
        size_t span=swizzled?linear_bytes:size_t(s.pitch)*t.height;''')
patch('''        ++submitted_work;context->CopySubresourceRegion(t.staging.Get(),0,box.left,box.top,0,t.texture.Get(),0,&box);''',
      '''        auto op=acquire_op(SubmitOp::Copy);op->destination=t.staging;op->source=t.texture;op->box=box;
        ++submitted_work;push(std::move(op));''')
patch('''        {Timer timing(counts.map_ms,profile);++counts.maps;''',
      '''        {Timer timing(counts.map_ms,profile);++counts.maps;barrier(BarrierReadback);''')
patch('''d.width=w;d.height=h;++submitted_work;context->ClearDepthStencilView(d.view.Get(),D3D11_CLEAR_DEPTH|D3D11_CLEAR_STENCIL,1,0);''',
      '''d.width=w;d.height=h;++submitted_work;
            auto op=acquire_op(SubmitOp::ClearDepth);op->dsv=d.view;push(std::move(op));''')
patch('''            std::vector<uint32_t> decoded(size_t(t.width)*t.height*faces);''',
      '''            auto op=acquire_op(SubmitOp::Update);op->bytes.resize(size_t(t.width)*t.height*faces*4);
            uint32_t *decoded=reinterpret_cast<uint32_t *>(op->bytes.data());''')
patch('''if(!nv2a_backend_decode_texture(&one,decoded.data()+size_t(face)*t.width*t.height))''',
      '''if(!nv2a_backend_decode_texture(&one,decoded+size_t(face)*t.width*t.height))''')
patch('''            ++submitted_work;
            for(UINT face=0;face<faces;++face)context->UpdateSubresource(cached.texture.Get(),face,nullptr,
                decoded.data()+size_t(face)*t.width*t.height,t.width*4,0);''',
      '''            op->destination=cached.texture;op->subresources=faces;op->row_pitch=t.width*4;
            op->subresource_bytes=size_t(t.width)*t.height*4;
            if(submit_test_late_texture){op->late_decode=true;op->late_texture=t;op->late_stride=stride;}
            ++submitted_work;push(std::move(op));''')
patch('    void bind_states(const DrawState &p,Depth *z) {', '    void bind_states(const DrawState &p,bool z) {')

# ------------------------------------------------------------- flush split
i, j = between('    void flush() {\n', '    void capture_dependent(')
old = s[i:j]
for anchor in ['owned_inputs.data(),input_bytes', 'context->DrawIndexed(raw.count,first_index,0);', 'for(const auto &v:queued) {']:
    assert anchor in old, anchor
s = s[:i] + r'''    // Prepare stage: guest-visible bookkeeping and an owned packet. Nothing
    // here waits for the context; push() hands the packet to the submit stage.
    void flush() {
        if(queued.empty()&&!active_raw)return;
        counts.flushes++;Timer timing(counts.flush_ms,profile);PhaseTimer phase(profile);
        const auto &p=pending;Target &t=*pending_target;Depth *z=depth(p.state,t.width,t.height);
        if(t.tracked&&!t.blocked)target(p.surface);
        phase.lap(counts.flush_target_ms);

        if(p.state.cull_enable&&p.state.cull_face==0x408){queued.clear();active_raw=nullptr;owned_inputs.clear();owned_indices.clear();return;}
        ++submitted_work;
        auto op=acquire_op(SubmitOp::Draw);auto &d=op->draw;
        d.state=p;d.target_width=t.width;d.target_height=t.height;
        D3D11_RECT scissor{LONG(p.surface.clip_x),LONG(p.surface.clip_y),LONG(p.surface.clip_x+p.surface.width),LONG(p.surface.clip_y+p.surface.height)};
        d.scissor[0]=scissor.left;d.scissor[1]=scissor.top;d.scissor[2]=scissor.right;d.scissor[3]=scissor.bottom;
        op->rtv=t.rtv;if(z)op->dsv=z->view;
        for(UINT st=0;st<4;++st){op->views[st]=pending_views[st];op->samplers[st]=pending_samplers[st];}
        Constants c{};c.viewport[0]=float(t.width);c.viewport[1]=float(t.height);
        c.viewport[2]=((p.surface.format>>4)&15)==1?1.0f/65535.0f:1.0f/16777215.0f;c.viewport[3]=float(p.textured);
        if(p.use_rc){const auto &rc=p.combiner;c.control[0]=rc.control;c.control[1]=rc.final0;c.control[2]=rc.final1;c.control[3]=rc.stage_program;
            for(UINT i=0;i<8;++i){c.stages[i][0]=rc.color_icw[i];c.stages[i][1]=rc.alpha_icw[i];c.stages[i][2]=rc.color_ocw[i];c.stages[i][3]=rc.alpha_ocw[i];unpack(rc.factor0[i],c.factor0[i]);unpack(rc.factor1[i],c.factor1[i]);}
            unpack(rc.final_c0,c.final0);unpack(rc.final_c1,c.final1);c.misc[0]=1;c.misc[2]=rc.other_stage_input;
            std::memcpy(c.bump_matrix,rc.bump_matrix,sizeof c.bump_matrix);}
        for(UINT st=0;st<4;++st){const auto &tex=p.textures[st];
            c.texture_scale[st][2]=tex.width?1.0f/tex.width:1;c.texture_scale[st][3]=tex.height?1.0f/tex.height:1;
            c.texture_scale[st][0]=normalized(tex.color)?1:c.texture_scale[st][2];c.texture_scale[st][1]=normalized(tex.color)?1:c.texture_scale[st][3];
            c.texture_flags[st]=(tex.valid?1:0)|(tex.cube?2:0);}
        unpack(p.fog,c.fog_color);std::swap(c.fog_color[0],c.fog_color[2]);
        c.tests[0]=p.state.alpha_test_enable;c.tests[1]=p.state.alpha_func;c.tests[2]=p.state.alpha_ref;c.tests[3]=p.clip_plane;
        static_assert(sizeof c==sizeof d.shader_constants,"packet constant layout");
        std::memcpy(d.shader_constants,&c,sizeof c);
        phase.lap(counts.flush_constants_ms);
        if(p.state.zpass_enable){D3D11_QUERY_DESC q{D3D11_QUERY_OCCLUSION,0};checked(device->CreateQuery(&q,&op->query),"occlusion query");
            occlusion.push_back(op->query);d.occlusion=true;}
        if(active_raw) {
            const auto &raw=*active_raw;d.resident=true;
            op->program_shader=active_program->shader;op->program_layout=active_program->layout;
            d.input_stride=active_program->input_stride;d.indexed=raw.indices!=nullptr;d.index_count=raw.count;
            d.input_vertices=raw.indices?raw.vertex_count:raw.count;
            if(active_program==&indexed_fixed_program){
                if(indexed_states.empty()||indexed_states.size()>60*68*4)stop("indexed fixed state capacity");
                ++indexed_fixed_flushes;indexed_fixed_state_bytes+=indexed_states.size()*4;
                d.constant_source=draw_packet::ConstantSource::FixedTable;d.table.swap(indexed_states);
            }else if(active_program->indexed_program){
                if(program_states.empty()||program_states.size()>4*768)stop("indexed program table extent");
                ++program_batch_flushes;d.constant_source=draw_packet::ConstantSource::ProgramTable;d.table.swap(program_states);
            }else{d.constant_source=draw_packet::ConstantSource::Single;std::memcpy(d.constants,raw.constants,sizeof d.constants);}
            std::memcpy(d.geometry_state,raw.scale,16);std::memcpy(d.geometry_state+4,raw.legacy,16);
            d.inputs.swap(owned_inputs);d.indices.swap(owned_indices);
        }
        // Positive homogeneous w makes the projected triangle convex. Bound
        // all possible color writes, with a pixel margin for raster rounding.
        // Unknown/nonpositive w conservatively retains the whole clip region.
        UINT left=std::min(UINT(scissor.left),t.width),top=std::min(UINT(scissor.top),t.height);
        UINT right=std::min(UINT(scissor.right),t.width),bottom=std::min(UINT(scissor.bottom),t.height);
        float lo_x=float(right),lo_y=float(bottom),hi_x=float(left),hi_y=float(top);bool bounded=!active_raw;
        if(!full_readback && p.state.color_mask)for(const auto &v:queued) {
            if(!std::isfinite(v.x)||!std::isfinite(v.y)||!std::isfinite(v.rhw)||v.rhw<=0){bounded=false;break;}
            lo_x=std::min(lo_x,v.x);lo_y=std::min(lo_y,v.y);hi_x=std::max(hi_x,v.x);hi_y=std::max(hi_y,v.y);
        }
        if(full_readback){left=top=0;right=t.width;bottom=t.height;}
        else if(!p.state.color_mask){left=top=0;right=bottom=1;}
        else if(bounded) {
            left=UINT(std::clamp(std::floor(lo_x)-1,float(left),float(right)));
            top=UINT(std::clamp(std::floor(lo_y)-1,float(top),float(bottom)));
            right=UINT(std::clamp(std::ceil(hi_x)+1,float(left),float(right)));
            bottom=UINT(std::clamp(std::ceil(hi_y)+1,float(top),float(bottom)));
        }
        // A one-pixel transfer also waits for real completion of depth-only
        // or wholly clipped draws; no guest semaphore is released early.
        if(left>=right||top>=bottom){left=top=0;right=bottom=1;}
        if(t.dirty){t.dirty_left=std::min(t.dirty_left,left);t.dirty_top=std::min(t.dirty_top,top);
            t.dirty_right=std::max(t.dirty_right,right);t.dirty_bottom=std::max(t.dirty_bottom,bottom);}
        else {t.dirty_left=left;t.dirty_top=top;t.dirty_right=right;t.dirty_bottom=bottom;}
        t.dirty=true;d.vertices.swap(queued);
        queued.clear();active_raw=nullptr;owned_inputs.clear();owned_indices.clear();
        push(std::move(op));
        phase.lap(counts.flush_bounds_ms);
    }
    // Submit stage: the D3D11 half of the former flush(), unchanged in order.
    // Reads only the packet and submit-owned state; never guest memory.
    void execute_draw(SubmitOp &op) {
        PhaseTimer phase(profile);const auto &d=op.draw;const auto &p=d.state;
        bind_states(p,op.dsv!=nullptr);
        ID3D11ShaderResourceView *none[4]{};context->PSSetShaderResources(0,4,none);
        ID3D11RenderTargetView *rt=op.rtv.Get();context->OMSetRenderTargets(1,&rt,op.dsv.Get());
        D3D11_VIEWPORT vp{};vp.Width=float(d.target_width);vp.Height=float(d.target_height);vp.MaxDepth=1;context->RSSetViewports(1,&vp);
        D3D11_RECT scissor{d.scissor[0],d.scissor[1],d.scissor[2],d.scissor[3]};
        context->RSSetScissorRects(1,&scissor);
        phase.lap(counts.flush_state_ms);
        upload_constant(constants.Get(),d.shader_constants,constant_snapshot,constant_valid);
        phase.lap(counts.flush_constants_ms);
        ID3D11Buffer *cb=constants.Get();context->VSSetConstantBuffers(0,1,&cb);context->PSSetConstantBuffers(0,1,&cb);
        context->VSSetShader(vs.Get(),nullptr,0);context->PSSetShader(ps.Get(),nullptr,0);context->IASetInputLayout(layout.Get());context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->GSSetShader(nullptr,nullptr,0);
        ID3D11ShaderResourceView *views[4];ID3D11SamplerState *sampler_states[4];
        for(UINT st=0;st<4;++st){views[st]=op.views[st].Get();sampler_states[st]=op.samplers[st].Get();}
        context->PSSetShaderResources(0,4,views);context->PSSetSamplers(0,4,sampler_states);
        UINT stride=sizeof(Nv2aVertex),offset=0;ID3D11Buffer *vb=vertices.Get();
        if(!unbound_upload)context->IASetVertexBuffers(0,1,&vb,&stride,&offset);
        phase.lap(counts.flush_bind_ms);
        if(op.query)context->Begin(op.query.Get());
        phase.lap(counts.flush_query_ms);
        if(d.resident) {
            using draw_packet::ConstantSource;
            if(d.constant_source==ConstantSource::FixedTable){
                if(!indexed_state_buffer){D3D11_BUFFER_DESC desc{};desc.ByteWidth=60*68*16;
                    desc.Usage=D3D11_USAGE_DYNAMIC;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
                    checked(device->CreateBuffer(&desc,nullptr,&indexed_state_buffer),"indexed fixed state buffer");}
                D3D11_MAPPED_SUBRESOURCE map{};checked(context->Map(indexed_state_buffer.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&map),"indexed fixed state upload");
                std::memcpy(map.pData,d.table.data(),d.table.size()*4);context->Unmap(indexed_state_buffer.Get(),0);
            }else if(d.constant_source==ConstantSource::ProgramTable){
                if(!program_state_table){D3D11_BUFFER_DESC desc{};desc.ByteWidth=4*3072;desc.Usage=D3D11_USAGE_DYNAMIC;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;checked(device->CreateBuffer(&desc,nullptr,&program_state_table),"indexed program table");}
                D3D11_MAPPED_SUBRESOURCE map{};checked(context->Map(program_state_table.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&map),"indexed program constants");
                std::memcpy(map.pData,d.table.data(),d.table.size()*4);context->Unmap(program_state_table.Get(),0);
            }else upload_constant(program_constants.Get(),d.constants,program_constant_snapshot,program_constant_valid);
            upload_constant(program_state.Get(),d.geometry_state,program_state_snapshot,program_state_valid);
            phase.lap(counts.flush_constants_ms);
            // This cursor is in bytes: successive shaders may have different
            // packed strides. Reinterpreting it as vertices could overwrite a
            // still-live range when switching to a smaller stride.
            UINT input_stride=d.input_stride;
            UINT input_bytes=d.input_vertices*input_stride;
            const uint32_t *indices=d.indexed?d.indices.data():nullptr;
            if(!geometry_trace.record(d.inputs.data(),input_bytes,indices,d.indexed?size_t(d.index_count)*4:0,input_stride))stop("geometry trace output");
            auto *cached=geometry_cache_enabled?geometry_cache.find(device.Get(),d.inputs.data(),input_bytes,
                indices,d.indexed?size_t(d.index_count)*4:0,input_stride):nullptr;
            phase.lap(counts.flush_cache_ms);
            UINT first_byte=cached?0:upload_vertices(program_vertices.Get(),d.inputs.data(),
                input_bytes,1,65536*256,program_vertex_used,1);
            phase.lap(counts.flush_geometry_ms);
            ID3D11Buffer *vertex_constants=d.constant_source==ConstantSource::FixedTable?indexed_state_buffer.Get():
                d.constant_source==ConstantSource::ProgramTable?program_state_table.Get():program_constants.Get();
            context->VSSetConstantBuffers(1,1,&vertex_constants);
            context->GSSetConstantBuffers(0,1,constants.GetAddressOf());context->GSSetConstantBuffers(2,1,program_state.GetAddressOf());
            context->VSSetShader(op.program_shader.Get(),nullptr,0);context->IASetInputLayout(op.program_layout.Get());
            context->GSSetShader(program_geometry.Get(),nullptr,0);
            stride=input_stride;offset=first_byte;vb=cached?cached->vertex_buffer.Get():program_vertices.Get();context->IASetVertexBuffers(0,1,&vb,&stride,&offset);
            phase.lap(counts.flush_bind_ms);
            if(d.indexed) {
                UINT first_index=cached?0:upload_vertices(program_indices.Get(),d.indices.data(),d.index_count,4,65536,program_index_used,2);
                phase.lap(counts.flush_geometry_ms);
                context->IASetIndexBuffer(cached?cached->index_buffer.Get():program_indices.Get(),DXGI_FORMAT_R32_UINT,0);
                phase.lap(counts.flush_bind_ms);
                if(!gpu_timestamps.begin(2,d.index_count))stop("GPU timestamp begin");
                context->DrawIndexed(d.index_count,first_index,0);
                if(!gpu_timestamps.end())stop("GPU timestamp end");
            } else {
                if(!gpu_timestamps.begin(1,d.index_count))stop("GPU timestamp begin");
                context->Draw(d.index_count,0);
                if(!gpu_timestamps.end())stop("GPU timestamp end");
            }
            phase.lap(counts.flush_draw_ms);
        }
        const auto &verts=d.vertices;
        for(size_t begin=0;begin<verts.size();){UINT n=UINT(std::min<size_t>(vertex_capacity-vertex_capacity%3,verts.size()-begin));
            UINT capacity=vertex_capacity,*used=&vertex_used;ID3D11Buffer *ordinary=vertices.Get();
            if(sized_uploads){
                capacity=32;while(capacity<n)capacity*=2;
                auto &upload=ordinary_uploads[capacity];
                if(!upload.buffer){D3D11_BUFFER_DESC desc{};desc.ByteWidth=capacity*sizeof(Nv2aVertex);desc.Usage=D3D11_USAGE_DYNAMIC;
                    desc.BindFlags=D3D11_BIND_VERTEX_BUFFER;desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
                    checked(device->CreateBuffer(&desc,nullptr,&upload.buffer),"sized ordinary upload");}
                ordinary=upload.buffer.Get();used=&upload.used;
            }
            UINT first=upload_vertices(ordinary,verts.data()+begin,n,sizeof(Nv2aVertex),capacity,*used,0);
            phase.lap(counts.flush_geometry_ms);
            if(unbound_upload)context->IASetVertexBuffers(0,1,&ordinary,&stride,&offset);
            phase.lap(counts.flush_bind_ms);
            if(!gpu_timestamps.begin(0,n))stop("GPU timestamp begin");
            context->Draw(n,first);
            if(!gpu_timestamps.end())stop("GPU timestamp end");
            begin+=n;phase.lap(counts.flush_draw_ms);}
        if(op.query)context->End(op.query.Get());
        phase.lap(counts.flush_query_ms);
    }
''' + s[j:]

# ------------------------------------------------------------------ barriers
patch('''        if(!dependent)return;captured=true;flush();''',
      '''        if(!dependent)return;captured=true;flush();barrier(BarrierCapture);''')
patch('''        flush();context->Flush();
        Timer timing(counts.query_ms,profile);''',
      '''        flush();barrier(BarrierZpass);context->Flush();
        Timer timing(counts.query_ms,profile);''')
patch('''        {Timer timing(counts.sync_ms,profile);flush();
        poll_completions(true);''',
      '''        {Timer timing(counts.sync_ms,profile);flush();barrier(BarrierSync);
        poll_completions(true);''')
patch('''        while(completion_count&&completed_ticket<through) {''',
      '''        if(submit_threaded&&submit_executed.load()!=submit_enqueued)barrier(BarrierProbe);
        while(completion_count&&completed_ticket<through) {''')
patch('''    void capture_boundary(){if(!capture.boundary(device.Get()))stop("RenderDoc frame capture");''',
      '''    void capture_boundary(){if(diagnostic_boundaries)barrier(BarrierCapture);
        if(!capture.boundary(device.Get()))stop("RenderDoc frame capture");''')
patch('''        capture.shutdown(device.Get());
        flush();poll_completions(true);for(auto &entry:targets)release_target(entry.second);''',
      '''        flush();barrier(BarrierShutdown);capture.shutdown(device.Get());
        poll_completions(true);for(auto &entry:targets)release_target(entry.second);
        stop_submit();''')
patch('''    ~Renderer(){
        capture.shutdown(device.Get());''',
      '''    ~Renderer(){
        stop_submit();
        capture.shutdown(device.Get());''')
patch('''        if(!profile||now-report_time<5000)return;''', '''        if(!profile||now-report_time<5000)return;
        report_submit();''')
# Constructor end: start the submit stage once the device and shaders exist.
patch('''        checked(device->CreateGeometryShader(geometry->GetBufferPointer(),geometry->GetBufferSize(),nullptr,&program_geometry),"program geometry");
        }
    }''', '''        checked(device->CreateGeometryShader(geometry->GetBufferPointer(),geometry->GetBufferSize(),nullptr,&program_geometry),"program geometry");
        }
        start_submit();
    }''')
assert 'context->' not in s[s.index('    void flush() {'):s.index('    void execute_draw(')], 'prepare flush must not touch the context'
out.write_text(s)
print('wrote', out)
