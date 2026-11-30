from pathlib import Path
import sys,json,hashlib
root=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True);receipt={}
p=root/'tests/test_renderer.cpp';s=p.read_text();receipt[str(p)]=hashlib.sha256(p.read_bytes()).hexdigest()
s=s.replace('extern "C" void nv2a_backend_register_execution_callbacks(void (*)(),void (*)(),uint32_t (*q)(int)){query_samples=q;}', 'static void (*submit_draw)();\nextern "C" void nv2a_backend_register_execution_callbacks(void (*submit)(),void (*)(),uint32_t (*q)(int)){submit_draw=submit;query_samples=q;}')
s=s.replace('int main(int argc,char **argv){', '#include "workload.h"\nint main(int argc,char **argv){\n if(argc==3&&!std::strcmp(argv[1],"--mixed")){_putenv_s("PUNISHER_RENDERER","d3d11");_putenv_s("PUNISHER_COMPACT_INPUTS","1");_putenv_s("PUNISHER_RESIDENT_PROGRAMS","1");probe_renderer_init();if(!backend||!program_draw||!submit_draw)return 95;int result=mixed_probe(argv[2]);probe_renderer_shutdown();return result;}')
(out/'fixture.cpp').write_text(s)
p=root/'src/renderer/d3d11_renderer.cpp';s=p.read_text();receipt[str(p)]=hashlib.sha256(p.read_bytes()).hexdigest()
extra='''
struct MixedMap {unsigned kind,bytes;double us;};
static std::vector<MixedMap> mixed_maps;static bool mixed_active=false;
extern "C" void mixed_reset(){mixed_maps.clear();mixed_maps.reserve(50000);mixed_active=true;}
extern "C" void mixed_report(){
 mixed_active=false;
 for(unsigned k=0;k<3;++k){std::vector<double> times;unsigned long long bytes=0;double total=0;
  for(auto r:mixed_maps)if(r.kind==k){times.push_back(r.us);total+=r.us;bytes+=r.bytes;}
  std::sort(times.begin(),times.end());
  std::printf("MAP kind=%u count=%zu bytes=%llu sum_us=%.6f p95_us=%.6f max_us=%.6f\\n",k,times.size(),bytes,total,times.empty()?0:times[(times.size()-1)*95/100],times.empty()?0:times.back());
 }
}
'''
s=s.replace('using Microsoft::WRL::ComPtr;','using Microsoft::WRL::ComPtr;\n'+extra)
needle='{PfbPhase pfb(1);checked(context->Map(buffer,0,first?D3D11_MAP_WRITE_NO_OVERWRITE:D3D11_MAP_WRITE_DISCARD,0,&mapped),"geometry upload map");}'
assert s.count(needle)==1
s=s.replace(needle,'auto mixed_begin=std::chrono::steady_clock::now();\n        '+needle+'\n        if(mixed_active)mixed_maps.push_back({kind,count*stride,std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-mixed_begin).count()});')
s=s.replace('class Renderer {','class Renderer {\npublic: // Offline fixture instrumentation access only.')
s+='''
// Copied fixture only: retain explicit captured EVENT/Flush boundaries rather
// than substituting an eager staging readback for every event query.
extern "C" void mixed_flush(){if(!renderer)stop("mixed renderer missing");renderer->flush();renderer->context->Flush();}
extern "C" void mixed_complete(){
 static ComPtr<ID3D11Query> event;
 if(!renderer)stop("mixed renderer missing");
 if(!event){D3D11_QUERY_DESC d{D3D11_QUERY_EVENT,0};checked(renderer->device->CreateQuery(&d,&event),"mixed event");}
 renderer->flush();renderer->context->End(event.Get());renderer->context->Flush();
 BOOL ready=FALSE;HRESULT hr;ULONGLONG begin=GetTickCount64();
 while((hr=renderer->context->GetData(event.Get(),&ready,sizeof ready,D3D11_ASYNC_GETDATA_DONOTFLUSH))==S_FALSE){if(GetTickCount64()-begin>5000)stop("mixed event timeout");SwitchToThread();}
 checked(hr,"mixed completion");if(hr!=S_OK||!ready)stop("mixed incomplete event");
}
'''
(out/'renderer.cpp').write_text(s)
for n in ['fixture.cpp','renderer.cpp']:receipt[n]=hashlib.sha256((out/n).read_bytes()).hexdigest()
(out/'receipt.json').write_text(json.dumps(receipt,indent=2))
