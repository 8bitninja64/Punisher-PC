/* Original bootstrap + complete effect graph through public GP device I/O. */
#include "audio_gp_transport.h"
#include "apu_regs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include <windows.h>
typedef struct Host {uint8_t *memory;uint32_t registers[0x5000/4];uint64_t reads,writes,fifo_bytes;} Host;
static char last_trace[64][256];static unsigned trace_count;
void probe_dsp_trace(const char *text){snprintf(last_trace[trace_count++%64],256,"%s",text);}
static void dump_trace(int signal_number){
    (void)signal_number;unsigned start=trace_count>64?trace_count-64:0;
    fprintf(stderr,"Last instructions before reference abort (%u total):\n",trace_count);
    for(unsigned i=start;i<trace_count;++i)fprintf(stderr,"%s\n",last_trace[i%64]);
}
static void need(int value,const char *message){if(!value){fprintf(stderr,"%s\n",message);exit(2);}}
static uint32_t word(const void *p){uint32_t value;memcpy(&value,p,4);return value;}
static void put(void *p,uint32_t value){memcpy(p,&value,4);}
static uint64_t hash_word(uint64_t hash,uint32_t value){for(unsigned i=0;i<4;++i){hash^=(value>>(i*8))&255;hash*=1099511628211ull;}return hash;}
static int memory(void *opaque,uint32_t address,void *buffer,size_t count,int write){
    Host *h=opaque;if(address>0x800000||count>0x800000-address)return 0;
    if(write){++h->writes;memcpy(h->memory+address,buffer,count);if(address>=0x400000&&address<0x402000)h->fifo_bytes+=count;}
    else{++h->reads;memcpy(buffer,h->memory+address,count);}return 1;
}
static uint32_t reg_read(void *opaque,uint32_t address){return ((Host *)opaque)->registers[address/4];}
static void reg_write(void *opaque,uint32_t address,uint32_t value){((Host *)opaque)->registers[address/4]=value;}
static size_t load(const char *path,uint8_t *dest,size_t maximum){
    FILE *f=fopen(path,"rb");need(f!=NULL,"Cannot open private payload");size_t count=fread(dest,1,maximum,f);need(!ferror(f)&&fgetc(f)==EOF,"Payload exceeds limit");fclose(f);return count;
}
static void save_sidecar(const char *base,const char *suffix,const void *data,size_t bytes){
    char path[4096];int n=snprintf(path,sizeof(path),"%s.%s.bin",base,suffix);need(n>0&&(size_t)n<sizeof(path),"Output path too long");
    FILE *f=fopen(path,"wb");need(f!=NULL,"Cannot open output snapshot");need(fwrite(data,1,bytes,f)==bytes,"Cannot save output snapshot");fclose(f);
}
int main(int argc,char **argv){
    need(argc>=5,"Usage: probe BOOTSTRAP PREPARED_IMAGE REFERENCE_GP_STATE OUTPUT_STATE [--omit-doorbell] [--frames N]");
    unsigned requested_frames=64;int omit=0,noise=0;
    for(int i=5;i<argc;++i){
        if(!strcmp(argv[i],"--omit-doorbell"))omit=1;
        else if(!strcmp(argv[i],"--noise"))noise=1;
        else if(!strcmp(argv[i],"--frames")&&i+1<argc){requested_frames=(unsigned)strtoul(argv[++i],NULL,10);need(requested_frames>=64&&requested_frames<=100000,"Invalid frame count");}
        else need(0,"Unknown probe argument");
    }
    signal(SIGABRT,dump_trace);
    Host host={0};host.memory=calloc(1,0x800000);need(host.memory!=NULL,"Allocation failed");
    reg_write(&host,NV_PAPU_GPSADDR,0x1000);reg_write(&host,NV_PAPU_GPSMAXSGE,511);
    for(unsigned i=0;i<512;++i)put(host.memory+0x1000+i*8,0x10000+i*0x1000);
    reg_write(&host,NV_PAPU_GPFADDR,0x3000);reg_write(&host,NV_PAPU_GPFMAXSGE,1);
    put(host.memory+0x3000,0x400000);put(host.memory+0x3008,0x401000);
    reg_write(&host,NV_PAPU_GPOFBASE0,0);reg_write(&host,NV_PAPU_GPOFEND0,0x2000);reg_write(&host,NV_PAPU_GPOFCUR0,0);
    size_t bootstrap_bytes=load(argv[1],host.memory+0x10000,0x800);
    need(bootstrap_bytes==0x5cc,"Unexpected original bootstrap size");
    PunisherGp *gp=punisher_gp_create((PunisherGpBus){&host,memory,reg_read,reg_write});need(gp!=NULL,"GP creation failed");
    need(punisher_gp_write(gp,0xfffc,1)&&punisher_gp_write(gp,0xff10,1)&&punisher_gp_write(gp,0xff14,0xff)&&punisher_gp_write(gp,0xfffc,3),"Original reset sequence failed");
    int32_t input[1024]={0},output[1024];
    int status=punisher_gp_frame(gp,input,output,2000000);
    fprintf(stderr,"bootstrap frame=%d fault=%u\n",status,punisher_gp_fault(gp));need(status==1,"Original bootstrap did not halt");
    uint8_t image[65536];size_t image_bytes=load(argv[2],image,sizeof(image));need(image_bytes>=0x818,"Short prepared image");
    /* Original download preserves the bootstrap and writes header + payload. */
    memcpy(host.memory+0x10800,image+0x800,image_bytes-0x800);put(host.memory+0x10810,omit?0:3);
    uint64_t nonzero=0,mix_hash=14695981039346656037ull;unsigned frames=0;uint32_t seed=0x71246813;
    size_t mix_words=(size_t)requested_frames*1024;
    int32_t *all_output=malloc(mix_words*sizeof(int32_t));need(all_output!=NULL,"Cannot allocate bounded output trace");
    LARGE_INTEGER frequency,begin,end;QueryPerformanceFrequency(&frequency);QueryPerformanceCounter(&begin);
    for(;frames<requested_frames;++frames){
        memset(input,0,sizeof(input));if(frames==2)input[10*32]=0x400000;
        if(noise&&frames>=2)for(unsigned b=0;b<=10;++b)for(unsigned i=0;i<32;++i){seed=seed*1664525u+1013904223u;input[b*32+i]=(int32_t)(seed>>9)-0x400000;}
        status=punisher_gp_frame(gp,input,output,2000000);
        if(status!=1)fprintf(stderr,"image frame=%u status=%d fault=%u doorbell=%x\n",frames,status,punisher_gp_fault(gp),word(host.memory+0x10810));
        need(status==1,"Original graph did not halt");
        memcpy(all_output+(size_t)frames*1024,output,sizeof(output));
    }
    QueryPerformanceCounter(&end);
    for(size_t i=0;i<mix_words;++i){nonzero+=all_output[i]!=0;mix_hash=hash_word(mix_hash,(uint32_t)all_output[i]);}
    need(word(host.memory+0x10810)==0,"Original DSP did not acknowledge download");
    fprintf(stderr,"graph frames=%u completed, doorbell=0, bus reads=%llu writes=%llu; verifying program\n",frames,(unsigned long long)host.reads,(unsigned long long)host.writes);
    /* The original bootstrap's actual DMA descriptor is authoritative. Its
       program destination precedes the CPU-advertised bootstrap length by two
       words: observed original instructions build X:$12 with destination $2971.
       Do not infer the code base from the host allocation/descriptor length. */
    unsigned code_words=word(image+0x804),code_differences=0;uint32_t dma_count,dma_destination;
    need(punisher_gp_read(gp,(0x12+2)*4,&dma_count)&&punisher_gp_read(gp,(0x12+3)*4,&dma_destination),"GP upload descriptor read failed");
    need(dma_count==code_words&&dma_destination==0x2971,"Unexpected original upload descriptor");
    unsigned program_base=dma_destination-0x2800;
    for(unsigned i=0;i<code_words;++i){uint32_t value;need(punisher_gp_read(gp,0xa000+(program_base+i)*4,&value),"GP program read failed");code_differences+=value!=(word(image+0x818+i*4)&0xffffff);}
    need(!code_differences,"Downloaded program differs from original decoded graph");
    uint8_t state[2216],expected[2216];need(load(argv[3],expected,sizeof(expected))==sizeof(expected),"Bad reference state");
    for(unsigned i=0;i<sizeof(state)/4;++i){uint32_t value;need(punisher_gp_read(gp,0x200+i*4,&value),"GP state read failed");put(state+i*4,value);}
    unsigned length_differences=0;
    for(unsigned i=0;i<14;++i)length_differences+=word(state+0xac+i*8)!=word(expected+0xac+i*8);
    need(!length_differences,"GP delay lengths differ from original title reference");
    need((word(state+16)&3)==3,"Original reverb did not initialize");
    FILE *file=fopen(argv[4],"wb");need(file!=NULL,"Cannot save GP state");need(fwrite(state,1,sizeof(state),file)==sizeof(state),"Cannot save complete GP state");fclose(file);
    uint64_t x_hash=14695981039346656037ull,y_hash=x_hash,scratch_hash=x_hash;
    uint32_t x_state[4096],y_state[2048];
    for(unsigned i=0;i<4096;++i){need(punisher_gp_read(gp,i*4,&x_state[i]),"X read failed");x_hash=hash_word(x_hash,x_state[i]);}
    for(unsigned i=0;i<2048;++i){need(punisher_gp_read(gp,0x6000+i*4,&y_state[i]),"Y read failed");y_hash=hash_word(y_hash,y_state[i]);}
    for(unsigned i=0;i<0x200000/4;++i)scratch_hash=hash_word(scratch_hash,word(host.memory+0x10000+i*4));
    save_sidecar(argv[4],"mix",all_output,mix_words*sizeof(int32_t));save_sidecar(argv[4],"x",x_state,sizeof(x_state));
    save_sidecar(argv[4],"y",y_state,sizeof(y_state));save_sidecar(argv[4],"scratch",host.memory+0x10000,0x200000);free(all_output);
    printf("{\"frames\":%u,\"program_base\":%u,\"code_words\":%u,\"code_differences\":%u,\"delay_length_differences\":%u,\"doorbell\":%u,\"bus_reads\":%llu,\"bus_writes\":%llu,\"fifo_bytes\":%llu,\"nonzero_mix_words\":%llu,\"mix_hash\":\"%016llx\",\"x_hash\":\"%016llx\",\"y_hash\":\"%016llx\",\"scratch_hash\":\"%016llx\",\"graph_ms\":%.6f}\n",frames,program_base,code_words,code_differences,length_differences,word(host.memory+0x10810),(unsigned long long)host.reads,(unsigned long long)host.writes,(unsigned long long)host.fifo_bytes,(unsigned long long)nonzero,(unsigned long long)mix_hash,(unsigned long long)x_hash,(unsigned long long)y_hash,(unsigned long long)scratch_hash,(end.QuadPart-begin.QuadPart)*1000.0/frequency.QuadPart);
    punisher_gp_destroy(gp);free(host.memory);return 0;
}
