#include "capture.h"
int main(int argc,char **argv) {
    if(argc!=3&&argc!=4)return 2;
    _putenv_s("PUNISHER_INPUT_TRACE",argv[1]);_putenv_s("PUNISHER_INPUT_TRACE_TRIGGER",argv[2]);
    uint32_t attributes[16][4]={{4096,16,2,4}};
    uint32_t indices[3]={7,8,7},stream[3]={0,1,0},program[4]={0,0,0,1};
    float inputs[8]={1,2,3,4,5,6,7,8},constants[192][4]={{0}};
    if(!input_trace_ready())return 3;
    if(argc==4){
        uint32_t *large=(uint32_t*)malloc(21844*4);
        float *values=(float*)calloc(21844*64,4);
        if(!large||!values)return 6;
        for(unsigned i=0;i<21844;++i)large[i]=i;
        for(unsigned i=0;i<512&&input_trace_ready();++i)
            input_trace_record(5,65535,0,0,attributes,21844,large,large,21844,16,values,1,program,&constants[0][0]);
        free(large);free(values);
        return input_trace.done?0:7;
    }
    for(unsigned i=0;i<512;++i){
        if(!input_trace_ready())return 4;
        input_trace_record(5,1,1,0,attributes,3,indices,stream,2,1,inputs,1,program,&constants[0][0]);
        inputs[0]+=1; /* Each copied record must retain its own previous bytes. */
    }
    if(input_trace_ready()||!input_trace.done||input_trace.bytes)return 5;
    return 0;
}
