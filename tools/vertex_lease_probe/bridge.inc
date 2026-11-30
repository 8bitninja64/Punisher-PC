// This fixture-only lease must be returned on its acquiring thread.
struct ProbeInputLease { RendererLock lock;DWORD thread=GetCurrentThreadId(); };
extern "C" void *probe_input_begin(unsigned va,unsigned bytes,unsigned long long *versions,unsigned capacity,unsigned *count){
    if(!deferred_enabled||!versions||!count)return nullptr;
    auto lease=std::make_unique<ProbeInputLease>();
    if(!get().probe_input_snapshot(va,bytes,versions,capacity,count))return nullptr;
    return lease.release();
}
extern "C" void probe_input_end(void *opaque){
    auto lease=static_cast<ProbeInputLease*>(opaque);
    if(!lease||lease->thread!=GetCurrentThreadId())stop("invalid input lease release");
    delete lease;
}

extern "C" unsigned probe_fault_count(){return probe_fault_entries.load();}
