// Diagnostic only: observe accepted resident draws, never bypass their decoding.
#include <array>
#include <vector>
#include <algorithm>
namespace input_observation {
struct Counts {unsigned callbacks=0,eligible=0,guard_failed=0,key_miss=0,changed=0,same_frame=0,cross_frame=0;};
struct Entry {std::vector<uint32_t> key;std::vector<unsigned long long> stamps;unsigned frame=0;};
static std::array<Entry,4096> entries;
static std::array<Counts,32> rows;
static std::vector<uint32_t> key;
static std::array<unsigned long long,32768> stamps;
static unsigned polls=0,first=0;static bool started=false,done=false;
static size_t owned_bytes=0;
static void record(unsigned frame,unsigned primitive,unsigned mask,unsigned compact,unsigned inlined,const uint32_t attrs[16][4],unsigned n,const uint32_t *indices,Counts &row){
 ++row.callbacks;
 if(mask!=7||!compact||inlined||!n||n>21844||
    attrs[0][1]!=20||attrs[0][2]!=2||attrs[0][3]!=3||
    attrs[1][1]!=4||attrs[1][2]!=0||attrs[1][3]!=4||
    attrs[2][1]!=20||attrs[2][2]!=2||attrs[2][3]!=2||
    uint64_t(attrs[0][0])+12!=attrs[2][0])return;
 ++row.eligible;key.clear();key.push_back(primitive);key.push_back(n);
 for(unsigned a=0;a<3;++a)for(unsigned c=0;c<4;++c)key.push_back(attrs[a][c]);
 uint32_t low=UINT32_MAX,high=0;for(unsigned i=0;i<n;++i){low=std::min(low,indices[i]);high=std::max(high,indices[i]);key.push_back(indices[i]);}
 uint64_t begin=uint64_t(attrs[0][0])+uint64_t(low)*20,end=uint64_t(attrs[0][0])+uint64_t(high)*20+20;
 uint64_t cb=uint64_t(attrs[1][0])+uint64_t(low)*4,ce=uint64_t(attrs[1][0])+uint64_t(high)*4+4;
 if(end>0x100000000ull||ce>0x100000000ull||end-begin>0x4000000||ce-cb>0x4000000){++row.guard_failed;return;}
 unsigned na=0,nb=0;void *a=probe_input_begin(unsigned(begin),unsigned(end-begin),stamps.data(),16384,&na);
 void *b=probe_input_begin(unsigned(cb),unsigned(ce-cb),stamps.data()+na,16384,&nb);
 if(!a||!b){if(b)probe_input_end(b);if(a)probe_input_end(a);++row.guard_failed;return;}
 uint64_t hash=1469598103934665603ull;for(auto v:key)hash=(hash^v)*1099511628211ull;
 auto &entry=entries[hash%entries.size()];
 if(entry.key!=key)++row.key_miss;
 else if(entry.stamps.size()!=na+nb||!std::equal(entry.stamps.begin(),entry.stamps.end(),stamps.begin()))++row.changed;
 else if(entry.frame==frame)++row.same_frame;else ++row.cross_frame;
 size_t before=entry.key.capacity()*4+entry.stamps.capacity()*8;
 entry.key=key;entry.stamps.assign(stamps.begin(),stamps.begin()+na+nb);entry.frame=frame;
 owned_bytes+=entry.key.capacity()*4+entry.stamps.capacity()*8-before;
 if(owned_bytes>16u*1024u*1024u)stop("input observation ownership bound");
 probe_input_end(b);probe_input_end(a);
}
static void finish(const char *path){
 FILE *file=std::fopen(path,"wx");if(!file)stop("input observation output create");
 bool ok=std::fprintf(file,"{\"schema\":1,\"frames\":32,\"first_flip\":%u,\"owned_bytes\":%zu,\"rows\":[",first,owned_bytes)>0;
 for(unsigned i=0;i<32;++i){auto &r=rows[i];ok&=std::fprintf(file,"%s{\"frame\":%u,\"callbacks\":%u,\"eligible\":%u,\"guard_failed\":%u,\"key_miss\":%u,\"changed\":%u,\"same_frame\":%u,\"cross_frame\":%u}",i?",":"",i,r.callbacks,r.eligible,r.guard_failed,r.key_miss,r.changed,r.same_frame,r.cross_frame)>0;}
 ok&=std::fprintf(file,"]}\n")>0;int closed=std::fclose(file);if(!ok||closed)stop("input observation output write");done=true;
 std::fprintf(stderr,"[INPUT OBSERVATION] completed 32 flip intervals; owned_bytes=%zu\n",owned_bytes);
}
}
extern "C" void probe_input_observe(unsigned primitive,unsigned mask,unsigned compact,unsigned inlined,const uint32_t attrs[16][4],unsigned n,const uint32_t *indices){
 using namespace input_observation;if(done)return;
 const char *path=std::getenv("PUNISHER_INPUT_OBSERVATION"),*trigger=std::getenv("PUNISHER_BENCH_TRIGGER");if(!path||!trigger)return;
 if(!started){if(polls++%1024)return;FILE *f=std::fopen(trigger,"rb");if(!f)return;if(std::fclose(f))stop("input observation trigger close");first=probe_observation_frame.load();started=true;}
 unsigned frame=probe_observation_frame.load()-first;if(frame>=32){finish(path);return;}
 record(frame,primitive,mask,compact,inlined,attrs,n,indices,rows[frame]);
}
