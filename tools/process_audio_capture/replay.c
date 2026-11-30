/* Replay retained PCM through the actual native XAudio2 backend, without a game.
 * Raw input must be stereo S16LE/48000, at most 30 seconds. The Python harness
 * validates WAV metadata, hashes input and waits for recorder readiness. */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "apu_xaudio2.h"
int wmain(int argc,wchar_t **argv) {
    if(argc!=2)return 2;
    FILE *file=_wfopen(argv[1],L"rb"); if(!file)return 2;
    fseek(file,0,SEEK_END); long size=ftell(file); rewind(file);
    if(size<=0||size>30*48000*4||size%4){fclose(file);return 2;}
    unsigned frames=(unsigned)size/4,padded=(frames+511u)&~511u;
    int16_t *pcm=calloc(padded,4); if(!pcm){fclose(file);return 2;}
    if(fread(pcm,1,size,file)!=(size_t)size){fclose(file);free(pcm);return 2;}
    fclose(file);
    if(!xa2_init()){free(pcm);return 1;}
    puts("READY actual-native-XAudio2");fflush(stdout);
    if(getchar()!='\n'){xa2_shutdown();free(pcm);return 1;}
    ULONGLONG deadline=GetTickCount64()+35000;
    int low,high,failed=0;
    xa2_pacing_marks(xa2_get_buffer_size(),xa2_get_buffer_count(),256,&low,&high);
    for(unsigned offset=0;offset<padded;offset+=256){
        while(xa2_queued_samples()>=high&&GetTickCount64()<deadline)Sleep(1);
        if(GetTickCount64()>=deadline||!xa2_submit_samples(pcm+offset*2,256)){failed=1;break;}
    }
    xa2_expect_drain();
    while(xa2_samples_played()<padded&&GetTickCount64()<deadline)Sleep(1);
    if(xa2_samples_played()!=padded)failed=1;
    printf("{\"source_frames\":%u,\"submitted_frames\":%u,\"played_frames\":%llu,\"underruns\":%u,\"complete\":%s}\n",
        frames,padded,(unsigned long long)xa2_samples_played(),xa2_underruns(),failed?"false":"true");
    xa2_shutdown();free(pcm);return failed?1:0;
}
