#include "../../src/renderer/frame_benchmark.h"
int main(){
 FrameBenchmark benchmark;benchmark.init();
 bool fast=std::getenv("FRAME_TEST_FAST")!=nullptr;
 for(unsigned i=0;i<(fast?100002u:40u);++i){benchmark.flip(i*100,i*4);if(!fast)Sleep(5);}
 return 42; // No capture requested, or trigger absent.
}
