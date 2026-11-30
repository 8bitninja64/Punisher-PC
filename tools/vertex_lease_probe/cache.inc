// Experimental CPU decoded-input ownership. Normal behavior is default-off.
namespace decoded_input_cache {
struct Entry {
 std::vector<uint32_t> key,stream;
 std::vector<unsigned long long> stamps;
 std::vector<float> decoded;
 size_t bytes()const{return key.capacity()*4+stream.capacity()*4+stamps.capacity()*8+decoded.capacity()*4;}
};
static std::array<Entry,4096> entries;
static size_t owned_bytes=0;
static uint64_t hits=0,misses=0,verified=0,declined=0;
struct Pending {
 void *a=nullptr,*b=nullptr;Entry *entry=nullptr;bool hit=false,verify=false;
 std::vector<uint32_t> key;
 std::vector<unsigned long long> stamps;
 ~Pending(){if(b)probe_input_end(b);if(a)probe_input_end(a);}
};
static int mode(){static int value=[](){const char *v=std::getenv("PUNISHER_VERTEX_CACHE");return !v?0:!std::strcmp(v,"verify")?2:!std::strcmp(v,"1")?1:0;}();return value;}
static Pending *begin(unsigned primitive,unsigned mask,unsigned compact,unsigned inlined,const uint32_t attrs[16][4],unsigned n,const uint32_t *indices,float *output,uint32_t *stream,uint32_t *vertices,int *skip,int selected){
 *skip=0;if(!selected)return nullptr;
 if(mask!=7||!compact||inlined||!n||n>21844||attrs[0][1]!=20||attrs[0][2]!=2||attrs[0][3]!=3||
 attrs[1][1]!=4||attrs[1][2]!=0||attrs[1][3]!=4||attrs[2][1]!=20||attrs[2][2]!=2||attrs[2][3]!=2||uint64_t(attrs[0][0])+12!=attrs[2][0])return nullptr;
 auto pending=std::make_unique<Pending>();pending->verify=selected==2;auto &key=pending->key;key.reserve(14+n);key.push_back(primitive);key.push_back(n);
 for(unsigned a=0;a<3;++a)for(unsigned c=0;c<4;++c)key.push_back(attrs[a][c]);
 uint32_t low=UINT32_MAX,high=0;for(unsigned i=0;i<n;++i){low=std::min(low,indices[i]);high=std::max(high,indices[i]);key.push_back(indices[i]);}
 uint64_t begin=uint64_t(attrs[0][0])+uint64_t(low)*20,end=uint64_t(attrs[0][0])+uint64_t(high)*20+20;
 uint64_t cb=uint64_t(attrs[1][0])+uint64_t(low)*4,ce=uint64_t(attrs[1][0])+uint64_t(high)*4+4;
 if(end>0x100000000ull||ce>0x100000000ull||end-begin>0x4000000||ce-cb>0x4000000){++declined;return nullptr;}
 unsigned na=0,nb=0;
 // Reuse bounded scratch capacity; leases prevent concurrent guest writers.
 static std::array<unsigned long long,32768> stamps;
 pending->a=probe_input_begin(unsigned(begin),unsigned(end-begin),stamps.data(),16384,&na);
 pending->b=probe_input_begin(unsigned(cb),unsigned(ce-cb),stamps.data()+na,16384,&nb);
 if(!pending->a||!pending->b){++declined;return nullptr;}
 pending->stamps.assign(stamps.begin(),stamps.begin()+na+nb);
 uint64_t hash=1469598103934665603ull;for(auto v:key)hash=(hash^v)*1099511628211ull;
 auto &entry=entries[hash%entries.size()];pending->entry=&entry;
 pending->hit=entry.key==key&&entry.stamps==pending->stamps;
 if(pending->hit){++hits;if(!pending->verify){
  if(entry.decoded.empty()||entry.decoded.size()%12||entry.decoded.size()/12>n||entry.stream.size()!=n)stop("invalid decoded cache entry");
  std::memcpy(output,entry.decoded.data(),entry.decoded.size()*4);std::memcpy(stream,entry.stream.data(),n*4);*vertices=unsigned(entry.decoded.size()/12);*skip=1;
 }}else ++misses;
 return pending.release();
}
static void finish(Pending *raw,const float *inputs,const uint32_t *stream,unsigned vertices){
 std::unique_ptr<Pending> pending(raw);if(!pending)return;
 auto &entry=*pending->entry;unsigned n=pending->key[1];if(!vertices||vertices>n)stop("decoded cache vertex count");
 if(pending->hit){if(pending->verify){
  if(entry.decoded.size()!=size_t(vertices)*12||entry.stream.size()!=n||std::memcmp(entry.decoded.data(),inputs,vertices*48)||std::memcmp(entry.stream.data(),stream,n*4))stop("decoded cache exact-output mismatch");
  ++verified;
 }}else{
  Entry fresh;fresh.key=std::move(pending->key);fresh.stamps=std::move(pending->stamps);fresh.stream.assign(stream,stream+n);fresh.decoded.assign(inputs,inputs+size_t(vertices)*12);
  size_t next=owned_bytes-entry.bytes()+fresh.bytes();if(next<=64u*1024u*1024u){entry=std::move(fresh);owned_bytes=next;}else ++declined;
 }
}
}
extern "C" void *probe_decoded_begin(unsigned primitive,unsigned mask,unsigned compact,unsigned inlined,const uint32_t attrs[16][4],unsigned n,const uint32_t *indices,float *output,uint32_t *stream,uint32_t *vertices,int *skip){
 return decoded_input_cache::begin(primitive,mask,compact,inlined,attrs,n,indices,output,stream,vertices,skip,decoded_input_cache::mode());
}
extern "C" void probe_decoded_finish(void *pending,const float *inputs,const uint32_t *stream,unsigned vertices){decoded_input_cache::finish(static_cast<decoded_input_cache::Pending*>(pending),inputs,stream,vertices);}
static void probe_decoded_report(){using namespace decoded_input_cache;if(mode())std::fprintf(stderr,"[DECODED CACHE] mode=%d hits=%llu misses=%llu verified=%llu declined=%llu owned_bytes=%zu\n",mode(),hits,misses,verified,declined,owned_bytes);}
