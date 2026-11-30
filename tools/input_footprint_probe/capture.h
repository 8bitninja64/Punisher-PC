#ifndef PUNISHER_INPUT_FOOTPRINT_CAPTURE_H
#define PUNISHER_INPUT_FOOTPRINT_CAPTURE_H
/* Diagnostic-only, single executor worker. Own decoded data, never reread guest
 * vertex memory. One bounded batch sequence, not a frame/performance capture. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INPUT_TRACE_CAPACITY (16u*1024u*1024u)
#define INPUT_TRACE_RECORDS 512u
static struct {
    int initialized, done;
    const char *path, *trigger;
    uint8_t *bytes;
    uint32_t used, records, polls;
} input_trace;

static void input_trace_fail(const char *message) {
    fprintf(stderr,"[INPUT TRACE ERROR] %s\n",message);exit(94);
}
static void input_trace_finish(uint32_t reason) {
    uint32_t header[5]={0x31545049u,1,input_trace.records,input_trace.used,reason};
    memcpy(input_trace.bytes,header,sizeof header);
    /* Refuse overwrite, including a previous partial diagnostic. */
    FILE *file=fopen(input_trace.path,"wbx");
    if(!file)input_trace_fail("create output");
    size_t written=fwrite(input_trace.bytes,1,input_trace.used,file);
    int closed=fclose(file);
    if(written!=input_trace.used||closed)input_trace_fail("write output");
    fprintf(stderr,"[INPUT TRACE] records=%u bytes=%u reason=%u\n",input_trace.records,input_trace.used,reason);
    free(input_trace.bytes);input_trace.bytes=NULL;input_trace.done=1;
}
static int input_trace_ready(void) {
    if(!input_trace.initialized){
        input_trace.initialized=1;input_trace.path=getenv("PUNISHER_INPUT_TRACE");
        input_trace.trigger=getenv("PUNISHER_INPUT_TRACE_TRIGGER");
        if(!input_trace.path||!input_trace.trigger)input_trace.done=1;
    }
    if(input_trace.done)return 0;
    if(input_trace.bytes)return 1;
    if(input_trace.polls++%1024)return 0;
    FILE *trigger=fopen(input_trace.trigger,"rb");
    if(!trigger)return 0;
    if(fclose(trigger))input_trace_fail("close trigger");
    input_trace.bytes=(uint8_t*)malloc(INPUT_TRACE_CAPACITY);
    if(!input_trace.bytes)input_trace_fail("allocate buffer");
    input_trace.used=20;return 1;
}
static void input_trace_append(const void *source,uint32_t bytes) {
    memcpy(input_trace.bytes+input_trace.used,source,bytes);input_trace.used+=bytes;
}
static void input_trace_record(uint32_t primitive,uint32_t mask,uint32_t compact,
    uint32_t inline_active,const uint32_t attributes[16][4],uint32_t n,
    const uint32_t *indices,const uint32_t *stream,uint32_t vertices,
    uint32_t lanes,const float *inputs,uint32_t instructions,const uint32_t *program,
    const float *constants) {
    if(!n||n>21844||!vertices||vertices>n||!lanes||lanes>16||!instructions||instructions>136)
        input_trace_fail("invalid record dimensions");
    uint32_t input_bytes=vertices*lanes*16;
    uint32_t header[10]={0,primitive,mask,compact,inline_active,n,vertices,lanes,instructions,input_bytes};
    header[0]=sizeof header+256+n*8+input_bytes+instructions*16+3072;
    if(header[0]>INPUT_TRACE_CAPACITY-input_trace.used){input_trace_finish(2);return;}
    input_trace_append(header,sizeof header);input_trace_append(attributes,256);
    input_trace_append(indices,n*4);input_trace_append(stream,n*4);
    input_trace_append(inputs,input_bytes);input_trace_append(program,instructions*16);
    input_trace_append(constants,3072);
    if(++input_trace.records==INPUT_TRACE_RECORDS)input_trace_finish(1);
}
#endif
