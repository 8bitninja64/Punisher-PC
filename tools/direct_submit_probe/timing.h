// Diagnostic only: event completion/error semantics match the existing fixture.
static double elapsed(Clock::time_point a,Clock::time_point b){return std::chrono::duration<double,std::milli>(b-a).count();}
static void timing_diagnostic(Gpu &gpu,IndexedPrograms &batch,const std::vector<Draw>&draws,const std::vector<CapturedProgram>&programs,const std::vector<uint8_t>&memory,const std::vector<float>&reference,size_t points){
 ComPtr<ID3D11Query> disjoint;std::array<ComPtr<ID3D11Query>,128> stamps;
 D3D11_QUERY_DESC desc{D3D11_QUERY_TIMESTAMP_DISJOINT,0};checked(gpu.device->CreateQuery(&desc,&disjoint));desc.Query=D3D11_QUERY_TIMESTAMP;
 for(auto &q:stamps)checked(gpu.device->CreateQuery(&desc,&q));
 unsigned stamp_count=0;draw_probe=[&](bool){require(stamp_count<stamps.size(),"timestamp capacity");gpu.context->End(stamps[stamp_count++].Get());};
 HANDLE timer=CreateWaitableTimerExW(nullptr,nullptr,CREATE_WAITABLE_TIMER_HIGH_RESOLUTION,TIMER_ALL_ACCESS);require(timer!=nullptr,"high resolution timer unavailable");
 auto run=[&](unsigned sample,unsigned pinned){
  const char *option=std::getenv("PUNISHER_PROBE_POLL_BACKOFF");bool backoff=option&&(std::string(option)!="alternate"||(sample%4==1||sample%4==2));
  stamp_count=0;batch.direct=(sample&1)!=0;batch.cpu_only=false;auto start=Clock::now();
  gpu.context->Begin(disjoint.Get());gpu.begin();for(size_t i=0;i<draws.size();++i)batch.submit(draws[i],programs[i],memory.data());batch.flush();
  gpu.context->End(disjoint.Get());auto submitted=Clock::now();gpu.context->End(gpu.completion.Get());gpu.context->Flush();auto flushed=Clock::now();
  BOOL ready=FALSE;HRESULT hr;unsigned polls=0,yields=0;double query_ms=0,yield_ms=0,max_yield_ms=0,max_query_ms=0;auto first_false=flushed,last_false=flushed;
  for(;;){auto before=Clock::now();hr=gpu.context->GetData(gpu.completion.Get(),&ready,sizeof ready,D3D11_ASYNC_GETDATA_DONOTFLUSH);auto after=Clock::now();double q=elapsed(before,after);query_ms+=q;max_query_ms=std::max(max_query_ms,q);++polls;
   if(hr!=S_FALSE)break;if(polls==1)first_false=after;last_false=after;require(elapsed(start,after)<10000,"GPU completion timeout");
   before=Clock::now();if(backoff&&polls>=16){LARGE_INTEGER delay;delay.QuadPart=-1000;require(SetWaitableTimer(timer,&delay,0,nullptr,nullptr,FALSE)!=FALSE,"set poll timer");require(WaitForSingleObject(timer,1000)==WAIT_OBJECT_0,"poll timer wait");}else SwitchToThread();after=Clock::now();double y=elapsed(before,after);yield_ms+=y;max_yield_ms=std::max(max_yield_ms,y);++yields;
  }
  checked(hr);require(ready!=FALSE,"incomplete GPU event");auto completed=Clock::now();gpu.complete=true;ID3D11Buffer *none=nullptr;UINT zero=0;gpu.context->SOSetTargets(1,&none,&zero);
  auto get=[&](ID3D11Query *q,void *data,UINT bytes){auto limit=Clock::now();HRESULT result;while((result=gpu.context->GetData(q,data,bytes,D3D11_ASYNC_GETDATA_DONOTFLUSH))==S_FALSE){require(elapsed(limit,Clock::now())<10000,"timestamp retrieval timeout");SwitchToThread();}checked(result);};
  D3D11_QUERY_DATA_TIMESTAMP_DISJOINT frequency{};get(disjoint.Get(),&frequency,sizeof frequency);require(!frequency.Disjoint&&frequency.Frequency,"invalid GPU clock interval");
  std::array<UINT64,128> times{};for(unsigned i=0;i<stamp_count;++i)get(stamps[i].Get(),&times[i],sizeof times[i]);require(stamp_count&&!(stamp_count&1),"unpaired draw stamps");
  double active=0;for(unsigned i=0;i<stamp_count;i+=2){require(times[i+1]>=times[i],"timestamp ordering");active+=double(times[i+1]-times[i])*1000/frequency.Frequency;}
  double envelope=double(times[stamp_count-1]-times[0])*1000/frequency.Frequency;
  require(!differences(reference,gpu.readback(points)),"diagnostic GPU output differs");
  std::printf("{\"sample\":%u,\"pinned\":%u,\"direct\":%u,\"backoff\":%u,\"draws\":%u,\"wall_ms\":%.6f,\"submit_ms\":%.6f,\"end_flush_ms\":%.6f,\"poll_ms\":%.6f,\"gpu_draw_ms\":%.6f,\"gpu_envelope_ms\":%.6f,\"query_ms\":%.6f,\"yield_ms\":%.6f,\"max_query_ms\":%.6f,\"max_yield_ms\":%.6f,\"last_false_to_ready_ms\":%.6f,\"polls\":%u,\"yields\":%u}\n",sample,pinned,unsigned(batch.direct),unsigned(backoff),stamp_count/2,elapsed(start,completed),elapsed(start,submitted),elapsed(submitted,flushed),elapsed(flushed,completed),active,envelope,query_ms,yield_ms,max_query_ms,max_yield_ms,yields?elapsed(last_false,completed):0,polls,yields);
 };
 // Alternate blocks so affinity is not confounded with only the initial warmup.
 for(unsigned block=0;block<4;++block){if(block&1){CpuPlacement placement;for(unsigned i=0;i<8;++i)run(block*8+i,1);}else for(unsigned i=0;i<8;++i)run(block*8+i,0);}
 CloseHandle(timer);draw_probe={};std::printf("timing_diagnostic=pass samples=32 backoff=%u; GPU intervals overlap CPU wall, envelope includes command gaps; no native speed claim\n",std::getenv("PUNISHER_PROBE_POLL_BACKOFF")!=nullptr);
}
