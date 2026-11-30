/* Replay recorded native GP traffic through the independent C or JIT core. */
#include "audio_gp_transport.h"
#include "audio_gp_trace.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <windows.h>
static FILE *source;
static FILE *states;
static FILE *timings;
static LARGE_INTEGER timing_frequency;
static unsigned records,frames,active_frames;
static uint8_t payload[0x100000];
static void need(int ok,const char *message){if(!ok){fprintf(stderr,"Trace mismatch record=%u frame=%u: %s\n",records,frames,message);exit(2);}}
static int64_t timing_begin(void){
    LARGE_INTEGER value={0};if(timings)QueryPerformanceCounter(&value);return value.QuadPart;
}
static void timing_end(const char *operation,unsigned record,unsigned frame,unsigned detail,int64_t begin){
    if(!timings)return;LARGE_INTEGER end;QueryPerformanceCounter(&end);
    need(fprintf(timings,"%s,%u,%u,%u,%.3f,%u\n",operation,record,frame,detail,
        (end.QuadPart-begin)*1000000.0/timing_frequency.QuadPart,records-record)>=0,"timing write");
}
static GpTraceRecord next(void){
    GpTraceRecord r;need(fread(&r,sizeof(r),1,source)==1,"missing record");++records;
    need(r.bytes<=sizeof(payload),"record too large");
    if(r.bytes)need(fread(payload,1,r.bytes,source)==r.bytes,"short payload");return r;
}
static int physical(void *opaque,uint32_t address,void *buffer,size_t count,int write){
    (void)opaque;GpTraceRecord r=next();
    if(r.kind!=(write?GP_TRACE_BUS_WRITE:GP_TRACE_BUS_READ)||r.a!=address||r.bytes!=count)
        fprintf(stderr,"Bus requested write=%d address=%08x bytes=%zu; recorded kind=%u address=%08x bytes=%u\n",write,address,count,r.kind,r.a,r.bytes);
    need(r.kind==(write?GP_TRACE_BUS_WRITE:GP_TRACE_BUS_READ)&&r.a==address&&r.bytes==count,"physical bus transaction");
    need(r.b==1,"recorded bus failure");
    if(write)need(!memcmp(buffer,payload,count),"physical bus write bytes");else memcpy(buffer,payload,count);
    return 1;
}
static uint32_t reg_read(void *opaque,uint32_t address){
    (void)opaque;GpTraceRecord r=next();need(r.kind==GP_TRACE_REG_READ&&r.a==address&&!r.bytes,"register read");return r.b;
}
static void reg_write(void *opaque,uint32_t address,uint32_t value){
    (void)opaque;GpTraceRecord r=next();need(r.kind==GP_TRACE_REG_WRITE&&r.a==address&&r.b==value&&!r.bytes,"register write");
}
static void save_state(PunisherGp *gp,int result){
    if(!states || frames>512 || result!=1)return;
    /* Bootstrap defines P:0..0x7ff. Reading untouched P poison deliberately
       asserts in the donor; preserve that check and exclude the unused tail. */
    uint32_t words[8192],header[3]={frames,(uint32_t)result,8192};unsigned at=0;
    const unsigned base[3]={0,0x6000,0xa000},count[3]={4096,2048,2048};
    for(unsigned space=0;space<3;++space)for(unsigned i=0;i<count[space];++i)
        need(punisher_gp_read(gp,base[space]+4*i,&words[at++]),"state read");
    need(fwrite(header,sizeof(header),1,states)==1&&fwrite(words,sizeof(words),1,states)==1,"state write");
}
int main(int argc,char **argv){
    need(argc>=2,"Usage: replay_trace TRACE [--zero-input] [--states FILE] [--timings NEW_CSV]");int zero=0;
    for(int i=2;i<argc;++i){
        if(!strcmp(argv[i],"--zero-input")){need(!zero,"duplicate zero option");zero=1;}
        else if(!strcmp(argv[i],"--states")){
            need(!states&&i+1<argc,"state path required once");states=fopen(argv[++i],"wb");need(states!=NULL,"state open");
            uint32_t state_header[4]={0x53545047,2,8192,512};need(fwrite(state_header,sizeof(state_header),1,states)==1,"state header");
        }else if(!strcmp(argv[i],"--timings")){
            need(!timings&&i+1<argc,"timing path required once");timings=fopen(argv[++i],"wx");need(timings!=NULL,"exclusive timing open");
            need(QueryPerformanceFrequency(&timing_frequency)&&timing_frequency.QuadPart>0,"timing clock");
            need(fputs("operation,record,frame,detail,elapsed_us,bus_records\n",timings)>=0,"timing header");
        }else need(0,"unknown option");
    }
    source=fopen(argv[1],"rb");need(source!=NULL,"cannot open trace");uint32_t header[4];
    need(fread(header,sizeof(header),1,source)==1&&header[0]==GP_TRACE_MAGIC&&header[1]==GP_TRACE_VERSION&&header[2]==sizeof(GpTraceRecord),"trace header");
    PunisherGp *gp=punisher_gp_create((PunisherGpBus){NULL,physical,reg_read,reg_write});need(gp!=NULL,"create");
    uint64_t output_words=0,input_samples=0,output_rails[2]={0},output_samples=0;
    double input_sum[32]={0},input_min[32]={0},input_max[32]={0},output_sum[2]={0};
    uint64_t input_rails[32]={0};int complete=0;
    unsigned cycle_differences=0,max_cycle_difference=0;
    while(!complete){
        GpTraceRecord r=next();
        if(r.kind==GP_TRACE_WRITE){
            need(!r.bytes,"MMIO write payload");unsigned record=records;int64_t begin=timing_begin();
            need(punisher_gp_write(gp,r.a,r.b),"MMIO write");timing_end("write",record,frames,r.a,begin);
        }
        else if(r.kind==GP_TRACE_READ){
            uint32_t value;need(!r.bytes&&r.b==4,"MMIO read shape");need(punisher_gp_read(gp,r.a,&value),"MMIO read");
            GpTraceRecord result=next();need(result.kind==GP_TRACE_READ_RESULT&&result.a==r.a&&result.b==value&&!result.bytes,"MMIO read result");
        }else if(r.kind==GP_TRACE_FLOAT_INPUT){
            need(r.bytes==4096,"float input shape");float values[1024];memcpy(values,payload,4096);input_samples+=32;
            for(unsigned b=0;b<32;++b)for(unsigned i=0;i<32;++i){
                double value=values[b*32+i];need(isfinite(value),"nonfinite VP output");input_sum[b]+=value;
                if(value<input_min[b])input_min[b]=value;if(value>input_max[b])input_max[b]=value;
                input_rails[b]+=value<=-1.0||value>=1.0;
            }
        }else if(r.kind==GP_TRACE_FRAME){
            int32_t input[1024],output[1024];need(r.bytes==4096,"frame input size");memcpy(input,payload,4096);
            if(zero)memset(input,0,sizeof(input));
            unsigned record=records;int64_t begin=timing_begin();
            int result=punisher_gp_frame(gp,input,output,r.b);++frames;
            timing_end("frame",record,frames,r.a,begin);
            GpTraceRecord expected=next();need(expected.kind==GP_TRACE_FRAME_RESULT&&expected.a==(uint32_t)result,"frame return");
            /* Backends account for instruction batches differently. Preserve
               and report timing differences; data/bus equivalence stays exact. */
            unsigned cycles=punisher_gp_cycles(gp),delta=cycles>expected.b?cycles-expected.b:expected.b-cycles;
            cycle_differences+=delta!=0;if(delta>max_cycle_difference)max_cycle_difference=delta;
            need(expected.bytes==(result==1?4096u:0u),"frame output size");
            save_state(gp,result);
            if(result==1){
                need(!memcmp(output,payload,4096),"frame output bytes");output_words+=1024;
                if(!r.a){++active_frames;output_samples+=32;
                    for(unsigned c=0;c<2;++c)for(unsigned i=0;i<32;++i){int32_t value=output[c*32+i];output_sum[c]+=value;output_rails[c]+=value<=-8388608||value>=8388352;}
                }
            }
        }else if(r.kind==GP_TRACE_END){
            need(!r.bytes&&r.b==1&&r.a==active_frames,"complete trace footer");complete=1;
        }else need(0,"unexpected top-level record");
    }
    need(fgetc(source)==EOF,"bytes after footer");fclose(source);if(states)need(!fclose(states),"state close");if(timings)need(!fclose(timings),"timing close");punisher_gp_destroy(gp);
    printf("{\"records\":%u,\"frames\":%u,\"active_frames\":%u,\"cycle_count_differences\":%u,\"max_cycle_count_difference\":%u,\"output_words\":%llu,\"output_samples_per_channel\":%llu,\"output_mean\":[%.9g,%.9g],\"output_rails\":[%llu,%llu],\"input_bins\":[",
        records,frames,active_frames,cycle_differences,max_cycle_difference,(unsigned long long)output_words,(unsigned long long)output_samples,
        output_samples?output_sum[0]/output_samples:0,output_samples?output_sum[1]/output_samples:0,
        (unsigned long long)output_rails[0],(unsigned long long)output_rails[1]);
    for(unsigned b=0;b<32;++b)printf("%s{\"bin\":%u,\"min\":%.9g,\"max\":%.9g,\"mean\":%.9g,\"rails\":%llu}",
        b?",":"",b,input_min[b],input_max[b],input_samples?input_sum[b]/input_samples:0,(unsigned long long)input_rails[b]);
    printf("]}\n");return 0;
}
