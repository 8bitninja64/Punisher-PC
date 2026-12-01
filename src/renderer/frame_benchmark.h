#pragma once
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "../probe_cpu_capture.h"
#include "../probe_pfb_capture.h"
// Diagnostic (PUNISHER_CPU_CAPTURE_SUBMIT=1): the second wall-stack capture
// samples the D3D11 submit thread instead of the game thread.
inline std::atomic<unsigned long> g_submit_thread_id{0};

// Optional bounded observation of completed guest flips. No game-state writes.
// Rows remain in memory during measurement; disk output happens after the final flip.
class FrameBenchmark {
    struct Row { double wall, gpu, game, process; unsigned long long texture, readback, graphics_cycles, game_cycles; };
    const char *output=nullptr,*trigger=nullptr;
    HANDLE game_thread=nullptr;
    LARGE_INTEGER frequency{},previous{},started{};
    unsigned limit=0,wall_limit_ms=0,min_wall_ms=0;
    bool active=false,cycle_counts=false;
    unsigned long long previous_graphics_cycles=0,previous_game_cycles=0;
    double previous_gpu=0,previous_game=0,previous_process=0;
    unsigned long long previous_texture=0,previous_readback=0;
    std::vector<Row> rows;
    static double cpu(HANDLE handle,bool process) {
        FILETIME created,exited,kernel,user;
        BOOL ok=process?GetProcessTimes(handle,&created,&exited,&kernel,&user):GetThreadTimes(handle,&created,&exited,&kernel,&user);
        if(!ok)return -1;
        ULARGE_INTEGER k{},u{};k.LowPart=kernel.dwLowDateTime;k.HighPart=kernel.dwHighDateTime;
        u.LowPart=user.dwLowDateTime;u.HighPart=user.dwHighDateTime;
        return double(k.QuadPart+u.QuadPart)/10000.0;
    }
public:
    void init() {
        output=std::getenv("PUNISHER_BENCH_CSV");trigger=std::getenv("PUNISHER_BENCH_TRIGGER");
        if(!output||!trigger)return;
        const char *cycles=std::getenv("PUNISHER_BENCH_CYCLES");
        if(cycles){
            if(cycles[0]!='1'||cycles[1]){std::fputs("[BENCH ERROR] invalid cycle option\n",stderr);std::exit(95);}
            cycle_counts=true;
        }
        const char *count=std::getenv("PUNISHER_BENCH_FRAMES");limit=count?std::strtoul(count,nullptr,10):180;
        if(!limit||limit>100000){std::fputs("[BENCH ERROR] invalid frame count\n",stderr);std::exit(95);}
        const char *deadline=std::getenv("PUNISHER_BENCH_MAX_MS");
        if(deadline){
            char *end=nullptr;unsigned long value=std::strtoul(deadline,&end,10);
            if(!*deadline||*end||value<1||value>30000){std::fputs("[BENCH ERROR] invalid wall deadline\n",stderr);std::exit(95);}
            wall_limit_ms=static_cast<unsigned>(value);
        }
        const char *minimum=std::getenv("PUNISHER_BENCH_MIN_MS");
        if(minimum){
            char *end=nullptr;unsigned long value=std::strtoul(minimum,&end,10);
            if(!*minimum||*end||value<1||value>150000 || (wall_limit_ms && value>wall_limit_ms)){
                std::fputs("[BENCH ERROR] invalid minimum duration\n",stderr);std::exit(95);
            }
            min_wall_ms=static_cast<unsigned>(value);
            std::fprintf(stderr,"[BENCH] minimum measurement ms=%u\n",min_wall_ms);
        }
        game_thread=OpenThread(THREAD_QUERY_LIMITED_INFORMATION,FALSE,GetCurrentThreadId());
        if(!game_thread||!QueryPerformanceFrequency(&frequency)){std::fputs("[BENCH ERROR] timing initialization\n",stderr);std::exit(95);}
        rows.reserve(min_wall_ms?100000:limit);
    }
    // PUNISHER_CPU_CAPTURE_MS / _LIMIT: sampling interval and sample cap (default 8 ms, 4096).
    static unsigned capture_env(const char *name,unsigned fallback){const char *v=std::getenv(name);int n=v?std::atoi(v):0;return n>0?(unsigned)n:fallback;}
    void flip(unsigned long long texture,unsigned long long readback) {
        if(!output||!trigger)return;
        if(!active&&GetFileAttributesA(trigger)==INVALID_FILE_ATTRIBUTES)return;
        LARGE_INTEGER now;QueryPerformanceCounter(&now);
        double gpu=cpu(GetCurrentThread(),false),game=cpu(game_thread,false),process=cpu(GetCurrentProcess(),true);
        if(gpu<0||game<0||process<0){std::fputs("[BENCH ERROR] CPU query\n",stderr);std::exit(95);}
        unsigned long long graphics_cycles=0,game_cycles=0;
        if(cycle_counts && (!QueryThreadCycleTime(GetCurrentThread(),&graphics_cycles) ||
            !QueryThreadCycleTime(game_thread,&game_cycles) ||
            (active&&(graphics_cycles<previous_graphics_cycles||game_cycles<previous_game_cycles)))){
            std::fputs("[BENCH ERROR] thread cycle query\n",stderr);std::exit(95);
        }
        if(active) rows.push_back({double(now.QuadPart-previous.QuadPart)*1000.0/frequency.QuadPart,
            gpu-previous_gpu,game-previous_game,process-previous_process,texture-previous_texture,readback-previous_readback,
            graphics_cycles-previous_graphics_cycles,game_cycles-previous_game_cycles});
        else {
            active=true;started=now;
            if(!probe_pfb_start(std::getenv("PUNISHER_PFB_CAPTURE"),GetThreadId(game_thread))){std::fputs("[BENCH ERROR] PFB capture initialization\n",stderr);std::exit(95);}
            if(!probe_cpu_capture_start_pair(std::getenv("PUNISHER_CPU_CAPTURE"),std::getenv("PUNISHER_GAME_CPU_CAPTURE"),(std::getenv("PUNISHER_CPU_CAPTURE_SUBMIT")&&g_submit_thread_id.load())?g_submit_thread_id.load():GetThreadId(game_thread),capture_env("PUNISHER_CPU_CAPTURE_MS",8),capture_env("PUNISHER_CPU_CAPTURE_LIMIT",4096))){
                std::fputs("[BENCH ERROR] CPU capture initialization\n",stderr);std::exit(95);
            }
            std::fprintf(stderr,"[BENCH] measurement started qpc=%lld freq=%lld\n",(long long)now.QuadPart,(long long)frequency.QuadPart);
        }
        previous=now;previous_gpu=gpu;previous_game=game;previous_process=process;
        previous_texture=texture;previous_readback=readback;
        previous_graphics_cycles=graphics_cycles;previous_game_cycles=game_cycles;
        // Only the graphics worker finalizes buffers, at a completed flip.
        // This cannot rescue a worker stuck inside a draw; the watchdog still applies.
        double elapsed_ms=double(now.QuadPart-started.QuadPart)*1000.0/frequency.QuadPart;
        bool complete=rows.size()>=limit && elapsed_ms>=min_wall_ms;
        bool capacity_reached=rows.size()>=100000;
        bool expired=wall_limit_ms&&double(now.QuadPart-started.QuadPart)*1000.0/frequency.QuadPart>=wall_limit_ms;
        if(!complete&&!expired&&!capacity_reached)return;
        if(!probe_pfb_finish()){std::fputs("[BENCH ERROR] PFB capture overflow or output failure\n",stderr);std::exit(95);}
        if(!probe_cpu_capture_finish()){
            std::fputs("[BENCH ERROR] CPU capture output\n",stderr);std::exit(95);
        }
        FILE *f=std::fopen(output,"w");if(!f){std::fputs("[BENCH ERROR] output open\n",stderr);std::exit(95);}
        std::fputs("frame_ms,gpu_thread_cpu_ms,game_thread_cpu_ms,process_cpu_ms,texture_checked_bytes,readback_bytes",f);
        if(cycle_counts)std::fputs(",graphics_thread_cycles,game_thread_cycles",f);
        std::fputc('\n',f);
        for(const auto &r:rows){
            std::fprintf(f,"%.6f,%.6f,%.6f,%.6f,%llu,%llu",r.wall,r.gpu,r.game,r.process,r.texture,r.readback);
            if(cycle_counts)std::fprintf(f,",%llu,%llu",r.graphics_cycles,r.game_cycles);
            std::fputc('\n',f);
        }
        if(std::fclose(f)){std::fputs("[BENCH ERROR] output close\n",stderr);std::exit(95);}
        if(complete)std::fprintf(stderr,"[BENCH] completed %zu flip intervals; controlled exit\n",rows.size());
        else if(capacity_reached)std::fprintf(stderr,"[BENCH PARTIAL] row capacity before minimum duration\n");
        else std::fprintf(stderr,"[BENCH PARTIAL] wall deadline; retained %zu of %u flip intervals\n",rows.size(),limit);
        std::fflush(stderr);
        ExitProcess(complete?0:97);
    }
};
