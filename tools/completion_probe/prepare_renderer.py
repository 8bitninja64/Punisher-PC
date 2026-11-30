"""Generate an offline renderer with exclusive GetData/yield wall-time counters."""
from pathlib import Path
import hashlib,json,sys
root=Path(__file__).resolve().parents[2]
source=root/'src/renderer/d3d11_renderer.cpp'
s=source.read_text()
old='''            while((hr=context->GetData(completion.Get(),&ready,sizeof ready,D3D11_ASYNC_GETDATA_DONOTFLUSH))==S_FALSE){
                last_false=probe_pfb_ticks();if(!first_false)first_false=last_false;
                if(GetTickCount64()-begin>10000)stop("GPU completion timeout");SwitchToThread();}'''
new='''            using DiagnosticClock=std::chrono::steady_clock;
            double diagnostic_get_ms=0,diagnostic_yield_ms=0;unsigned diagnostic_false=0;
            auto diagnostic_begin=DiagnosticClock::now();
            for(;;){
                auto t=DiagnosticClock::now();
                hr=context->GetData(completion.Get(),&ready,sizeof ready,D3D11_ASYNC_GETDATA_DONOTFLUSH);
                diagnostic_get_ms+=std::chrono::duration<double,std::milli>(DiagnosticClock::now()-t).count();
                if(hr!=S_FALSE)break;
                ++diagnostic_false;
                last_false=probe_pfb_ticks();if(!first_false)first_false=last_false;
                if(GetTickCount64()-begin>10000)stop("GPU completion timeout");
                t=DiagnosticClock::now();SwitchToThread();
                diagnostic_yield_ms+=std::chrono::duration<double,std::milli>(DiagnosticClock::now()-t).count();
            }
            double diagnostic_wall=std::chrono::duration<double,std::milli>(DiagnosticClock::now()-diagnostic_begin).count();
            std::fprintf(stderr,"[WAIT SPLIT] query=%llu wall_ms=%.6f getdata_ms=%.6f yield_ms=%.6f false=%u hr=%ld ready=%d\\n",completion_waits,diagnostic_wall,diagnostic_get_ms,diagnostic_yield_ms,diagnostic_false,long(hr),int(ready));'''
assert s.count(old)==1
out=Path(sys.argv[1]);out.parent.mkdir(parents=True,exist_ok=True);out.write_text(s.replace(old,new))
out.with_suffix('.json').write_text(json.dumps(dict(source_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),generated_sha256=hashlib.sha256(out.read_bytes()).hexdigest()),indent=2)+'\n')
