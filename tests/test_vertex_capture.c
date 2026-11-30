#include "nv2a_vsh_interp.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <direct.h>
int main(int argc,char**argv) {
    char prefix[1024],trigger[1024],path[1024];
    unsigned program[4]={0,(1u<<21)|0x1b,2u<<26,(15u<<12)|(1u<<11)|1};
    float input[16][4]={{1,2,3,4}};
    Nv2aVshOutput output;
    if(argc!=2)return 2;
    _mkdir(argv[1]);
    snprintf(prefix,sizeof prefix,"%s/vertex",argv[1]);
    snprintf(trigger,sizeof trigger,"%s/trigger",argv[1]);
    remove(trigger);
    for(unsigned i=0;i<256;++i){snprintf(path,sizeof path,"%s%04u.bin",prefix,i);remove(path);}
    _putenv_s("PUNISHER_VERTEX_CAPTURE",prefix);_putenv_s("PUNISHER_VERTEX_TRIGGER",trigger);
    nv2a_vsh_set_load_slot(0);for(unsigned i=0;i<4;++i)nv2a_vsh_program_word(program[i]);
    nv2a_vsh_set_start_slot(0);
    for(unsigned i=0;i<8192;++i)if(!nv2a_vsh_run(input,&output))return 3;
    snprintf(path,sizeof path,"%s0000.bin",prefix);
    FILE *f=fopen(path,"rb");if(f){fclose(f);return 4;}
    f=fopen(trigger,"wb");if(!f)return 5;fclose(f);
    nv2a_vsh_set_cxt_write(1);
    for(unsigned i=0;i<8192;++i)nv2a_vsh_run(input,&output);
    f=fopen(path,"rb");if(f){fclose(f);return 6;}
    nv2a_vsh_set_cxt_write(0);
    for(unsigned i=0;i<8192;++i)nv2a_vsh_run(input,&output);
    for(unsigned i=0;i<9;++i) {
        unsigned header[4];long length;
        snprintf(path,sizeof path,"%s%04u.bin",prefix,i);f=fopen(path,"rb");
        if(i==8){if(f){fclose(f);return 7;}break;}
        if(!f)return 8;
        if(fread(header,sizeof header,1,f)!=1)return 9;
        fseek(f,0,SEEK_END);length=ftell(f);
        if(length!=5648||header[0]!=0x56534332||header[1]!=0||header[2]!=0||header[3]!=1)return 10;
        Nv2aVshOutput captured;
        fseek(f,5520,SEEK_SET);if(fread(&captured,sizeof captured,1,f)!=1)return 11;
        fclose(f);if(memcmp(&captured,&output,sizeof output))return 12;
    }
    puts("capture gate, context exclusion, per-program bound and CPU output verified");return 0;
}
