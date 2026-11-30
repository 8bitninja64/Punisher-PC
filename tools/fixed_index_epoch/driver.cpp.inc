extern "C" void fixed_epoch_select(int);
extern "C" int fixed_epoch_checks(void);
extern "C" void fixed_owned_enable(int);
extern "C" void fixed_indexed_enable(int);
extern "C" void indexed_state_sequence(unsigned,unsigned,unsigned);
static int epoch_benchmark(){
 uint64_t expected=0;unsigned failures=0;
 for(unsigned strips:{1u,4u,16u})for(unsigned order=0;order<4;++order){
  unsigned path=order==1||order==2;
  fixed_epoch_select(path);fixed_owned_enable(3);fixed_indexed_enable(1);fixed_submission_select(1,0);
  fixed_submission_setup(5,0,6,17);fixed_submission_clear();
  indexed_state_sequence(5,125,strips);fixed_submission_pixels();
  auto begin=Clock::now();
  for(unsigned repeat=0;repeat<100;++repeat){indexed_state_sequence(5,125,strips);fixed_submission_drain();}
  auto pixels=fixed_submission_pixels();double ms=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();
  uint64_t digest=hash(pixels);if(order==0)expected=digest;else failures+=digest!=expected;
  std::printf("{\"order\":%u,\"epoch\":%u,\"strips\":%u,\"sequences\":100,\"total_ms\":%.6f,\"digest\":\"%016llx\"}\n",order,path,strips,ms,(unsigned long long)digest);
 }
 return failures?1:0;
}
