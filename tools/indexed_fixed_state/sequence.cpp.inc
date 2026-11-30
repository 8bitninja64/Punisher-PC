extern "C" void fixed_indexed_enable(int);
extern "C" unsigned long long fixed_indexed_flush_count();
extern "C" unsigned long long fixed_indexed_upload_bytes();
extern "C" void indexed_state_sequence(unsigned,unsigned,unsigned);
static int indexed_state_test(){
 uint32_t pixels[3][4096];unsigned failures=0;
 for(unsigned mode=0;mode<7;++mode)for(unsigned count:{1u,2u,59u,60u,61u,125u}){
  for(unsigned path=0;path<3;++path){
   fixed_owned_enable(path?3:0);fixed_indexed_enable(path==2);fixed_submission_select(path!=0,0);
   fixed_submission_setup(mode,0,3,17);fixed_submission_clear();indexed_state_sequence(mode,count,1);
   std::memcpy(pixels[path],fixed_submission_pixels(),sizeof pixels[path]);
  }
  unsigned different=0,coverage=0,visible=0;
  for(unsigned p=0;p<4096;++p){
   visible+=pixels[0][p]!=0xff102030;
   coverage+=(pixels[0][p]!=0xff102030)!=(pixels[2][p]!=0xff102030);
   different+=pixels[1][p]!=pixels[2][p];
   if(mode==0&&count==1&&pixels[1][p]!=pixels[2][p])std::printf("indexed pixel=%u cpu=%08x legacy=%08x indexed=%08x\n",p,pixels[0][p],pixels[1][p],pixels[2][p]);
   for(unsigned k=0;k<4;++k)failures+=std::abs(int((pixels[0][p]>>(k*8))&255)-int((pixels[2][p]>>(k*8))&255))>1;
  }
  failures+=different||coverage||!visible;
  unsigned long long flushes=fixed_indexed_flush_count();
  failures+=flushes!=(count+59)/60;
  std::printf("indexed mode=%u count=%u visible=%u different=%u coverage=%u flushes=%llu failures=%u\n",mode,count,visible,different,coverage,flushes,failures);
 }
 if(failures){std::printf("indexed-state output mismatch failures=%u\n",failures);probe_renderer_shutdown();return 1;}
 for(unsigned strips:{1u,4u,16u})for(unsigned round=0;round<4;++round)for(unsigned order=0;order<3;++order){
  unsigned path=(round+order)%3;fixed_owned_enable(path?3:0);fixed_indexed_enable(path==2);fixed_submission_select(path!=0,0);
  fixed_submission_setup(5,0,3,17);fixed_submission_clear();
  auto begin=Clock::now();
  for(unsigned repeat=0;repeat<100;++repeat){indexed_state_sequence(5,125,strips);fixed_submission_drain();}
  double elapsed=std::chrono::duration<double,std::milli>(Clock::now()-begin).count();
  std::printf("{\"round\":%u,\"path\":%u,\"sequences\":100,\"states_per_sequence\":125,\"strips_per_state\":%u,\"total_ms\":%.6f,\"indexed_flushes\":%llu,\"state_bytes\":%llu}\n",round,path,strips,elapsed,fixed_indexed_flush_count(),fixed_indexed_upload_bytes());
 }
 probe_renderer_shutdown();return 0;
}
