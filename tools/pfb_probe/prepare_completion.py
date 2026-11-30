"""Instrument only a copied offline fixture; preserve the production reference test."""
from pathlib import Path
import sys,json,hashlib
root=Path(__file__).resolve().parents[2];source=root/'tests/test_resource_alias.cpp';out=Path(sys.argv[1]);s=source.read_text()
needle='   for(unsigned repeat=0;repeat<16;++repeat)sync_gpu();'
assert s.count(needle)==1
replacement='''   for(unsigned repeat=0;repeat<16;++repeat){
    sync_gpu();
    unsigned n=epoch*16+repeat+1;
    double elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
    if(n%128==0 || elapsed>=20000){
     FILETIME created,exit,kernel,user;GetThreadTimes(GetCurrentThread(),&created,&exit,&kernel,&user);
     ULARGE_INTEGER k{},u{};k.LowPart=kernel.dwLowDateTime;k.HighPart=kernel.dwHighDateTime;u.LowPart=user.dwLowDateTime;u.HighPart=user.dwHighDateTime;
     unsigned long long dw,dr;double dm;probe_renderer_completion_stats(&dw,&dr,&dm);
     std::fprintf(stderr,"[COMPLETION PROGRESS] queries=%u wall_ms=%.3f thread_cpu_ms=%.3f completion_wall_ms=%.3f waits=%llu reused=%llu\\n",n,elapsed,double(k.QuadPart+u.QuadPart)/10000,dm-ms_before,dw-before,dr-reused_before);std::fflush(stderr);
     if(elapsed>=20000){std::fprintf(stderr,"[COMPLETION PROGRESS] bounded partial diagnostic, not a test pass\\n");return 97;}
    }
   }'''
s=s.replace(needle,replacement)
s=s.replace('#include <windows.h>','#include <windows.h>\n#include "probe_pfb_capture.h"')
s=s.replace('  auto begin=std::chrono::steady_clock::now();\n  for(unsigned epoch=0;epoch<128;++epoch){','  if(!probe_pfb_start(std::getenv("PUNISHER_COMPLETION_TRACE"),GetCurrentThreadId()))return 96;\n  auto begin=std::chrono::steady_clock::now();\n  for(unsigned epoch=0;epoch<128;++epoch){')
s=s.replace('return 97;','probe_pfb_finish();return 97;')
s=s.replace('  CHECK(waits-before==(completion_reference?2048:128));','  if(!probe_pfb_finish())return 96;\n  CHECK(waits-before==(completion_reference?2048:128));')
out.write_text(s)
out.with_suffix('.json').write_text(json.dumps(dict(source_sha256=hashlib.sha256(source.read_bytes()).hexdigest(),generated_sha256=hashlib.sha256(out.read_bytes()).hexdigest(),limit_ms=20000,partial_exit=97),indent=2)+'\n')
