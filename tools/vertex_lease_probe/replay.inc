#include <algorithm>
#include <array>
#include <fstream>
#include <stdexcept>
#include <vector>
extern "C" void reference_decode_split(const void*,uint32_t,uint32_t,float*);
namespace lease_replay {
struct Packet {uint32_t position,color;std::array<uint8_t,24> bytes;};
static_assert(sizeof(Packet)==32);
struct Draw {std::vector<Packet> packets;std::vector<uint32_t> indices;std::vector<float> expected;};
static void require(bool value,const char *message){if(!value)throw std::runtime_error(message);}
template<class T> void read(std::ifstream &f,T *p,size_t n){f.read(reinterpret_cast<char*>(p),n*sizeof(T));require(bool(f),"truncated workload");}
struct Entry {std::vector<uint32_t> key;std::vector<float> decoded;std::vector<unsigned long long> versions;};
struct Cache {std::array<Entry,4096> entries;unsigned hits=0,misses=0;};
static volatile uint64_t sink=0;
static void run(const char *path,void *physical){
 std::ifstream f(path,std::ios::binary);uint32_t h[2];read(f,h,2);require(h[0]==0x31544149&&h[1]>0&&h[1]<=512,"header");
 std::vector<Draw> draws;std::vector<uint8_t> written(64u<<20);auto memory=static_cast<uint8_t*>(physical);
 auto put=[&](uint32_t a,const uint8_t *p,size_t n){require(a&&uint64_t(a)+n<=written.size(),"range");for(size_t i=0;i<n;++i){require(!written[a+i]||memory[a+i]==p[i],"conflicting reconstructed bytes");memory[a+i]=p[i];written[a+i]=1;}};
 for(unsigned i=0;i<h[1];++i){uint32_t n[2];read(f,n,2);require(n[0]&&n[0]<=21844&&n[1]>=n[0]&&n[1]<=21844,"counts");Draw d;
  d.packets.resize(n[0]);d.indices.resize(n[1]);d.expected.resize(n[0]*12);read(f,d.packets.data(),n[0]);read(f,d.indices.data(),n[1]);read(f,d.expected.data(),n[0]*12);
  for(auto &p:d.packets){put(p.position,p.bytes.data(),12);put(p.color,p.bytes.data()+12,4);put(p.position+12,p.bytes.data()+16,8);}for(auto i:d.indices)require(i<n[0],"index");draws.push_back(std::move(d));
 }require(f.peek()==EOF,"trailing data");
 std::vector<float> decoded,owned;std::vector<uint32_t> key,owned_indices;std::vector<unsigned long long> versions(32768);
 auto execute=[&](Cache *cache,bool verify){
  for(auto &d:draws){decoded.resize(d.expected.size());Entry *entry=nullptr;void *a=nullptr,*b=nullptr;unsigned na=0,nb=0;
   if(cache){key.clear();uint64_t hash=1469598103934665603ull;uint32_t lo=~0u,hi=0,clo=~0u,chi=0;
    auto add=[&](uint32_t v){key.push_back(v);hash=(hash^v)*1099511628211ull;};add(uint32_t(d.packets.size()));add(uint32_t(d.indices.size()));
    for(auto &p:d.packets){add(p.position);add(p.color);lo=std::min(lo,p.position);hi=std::max(hi,p.position+20);clo=std::min(clo,p.color);chi=std::max(chi,p.color+4);}for(auto i:d.indices)add(i);
    entry=&cache->entries[hash%cache->entries.size()];
    a=probe_input_begin(0x80000000u+lo,hi-lo,versions.data(),16384,&na);
    b=probe_input_begin(0x80000000u+clo,chi-clo,versions.data()+na,16384,&nb);
    require(a&&b,"eligible reconstructed input unexpectedly unguardable");
   }
   bool hit=entry&&entry->key==key&&entry->versions.size()==na+nb&&std::equal(entry->versions.begin(),entry->versions.end(),versions.begin());
   if(hit){owned=entry->decoded;++cache->hits;}
   else {for(size_t i=0;i<d.packets.size();++i)reference_decode_split(memory,d.packets[i].position,d.packets[i].color,decoded.data()+i*12);
    owned=decoded;if(entry){entry->key=key;entry->versions.assign(versions.begin(),versions.begin()+na+nb);entry->decoded=decoded;++cache->misses;}}
   owned_indices=d.indices;if(b)probe_input_end(b);if(a)probe_input_end(a);
   if(verify)require(!std::memcmp(owned.data(),d.expected.data(),owned.size()*4),"decoded output differs");
   uint32_t bits;std::memcpy(&bits,owned.data(),4);sink=sink+bits+owned_indices.back();
  }
 };
 execute(nullptr,true);Cache qualification;execute(&qualification,true);execute(&qualification,true);
 // Same-value writes through the tiled alias must invalidate cached generations.
 unsigned before=qualification.misses;
 for(auto &d:draws){auto p=reinterpret_cast<volatile uint32_t*>(offset+0xF0000000ull+d.packets[0].position);uint32_t v=*p;*p=v;}
 execute(&qualification,true);require(qualification.misses>before,"mutation failed to invalidate cache");
 DWORD_PTR process,system;require(GetProcessAffinityMask(GetCurrentProcess(),&process,&system)!=0,"affinity query");auto previous=SetThreadAffinityMask(GetCurrentThread(),process&(~process+1));require(previous!=0,"affinity set");
 std::printf("lease_replay qualification=pass draws=%zu mutation_misses=%u scope=CPU_decode_lookup_lease_owned_copy_no_GPU_no_native\n",draws.size(),qualification.misses-before);
 for(unsigned cold=0;cold<2;++cold)for(unsigned order=0;order<4;++order)for(unsigned slot=0;slot<2;++slot){bool candidate=((order%2)==0)?slot==1:slot==0;Cache cache;
  auto start=std::chrono::steady_clock::now();for(unsigned repeat=0;repeat<100;++repeat){if(candidate&&cold)for(auto &e:cache.entries)e=Entry{};execute(candidate?&cache:nullptr,false);}
  double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
  std::printf("lease_replay cold_cache=%u order=%u candidate=%u repeats=100 wall_ms=%.6f hits=%u misses=%u\n",cold,order,unsigned(candidate),ms,cache.hits,cache.misses);
 }
 SetThreadAffinityMask(GetCurrentThread(),previous);
}
}
