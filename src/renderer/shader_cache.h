#pragma once
// Persistent HLSL bytecode cache (PUNISHER_SHADER_CACHE=<folder>).
//
// D3DCompile runs under the renderer lock: about 5 s for the main shaders at the
// first clear, 3.4 s for the fixed-function shader and about 0.2 s for each new
// vertex program at level load. That delays startup, causes a hitch the first
// time a program appears, and stalls the release publisher.
// The cache stores the compiler's exact output keyed by SHA-256 of everything
// that determines it:
// - a format tag;
// - the compiler DLL (path, size, write time);
// - source, macros, entry point, profile and flags.
// Files end with a SHA-256 of their bytecode; a mismatched or unreadable file
// is recompiled.
// PUNISHER_SHADER_CACHE_VERIFY=1 always compiles and stops on any difference
// from the cached bytes. Unset: D3DCompile every time (the reference).
#include <windows.h>
#include <bcrypt.h>
#include <d3dcompiler.h>
#ifndef _WIN32
#include <vkd3d_shader.h>
#endif
#include <wrl/client.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

class ShaderCache {
    std::string folder;
    bool verify=false;
    std::string compiler_identity;
public:
    unsigned long long hits=0,misses=0,writes=0,rejected=0,verified=0;
    double compile_ms=0;
    ShaderCache() {
        if(const char *dir=std::getenv("PUNISHER_SHADER_CACHE"))folder=dir;
        const char *v=std::getenv("PUNISHER_SHADER_CACHE_VERIFY");verify=v&&v[0]=='1';
        if(folder.empty())return;
        CreateDirectoryA(folder.c_str(),nullptr);
        if(GetFileAttributesA(folder.c_str())==INVALID_FILE_ATTRIBUTES){std::fprintf(stderr,"[SHADER CACHE] folder unavailable; compiling\n");folder.clear();return;}
#ifndef _WIN32
        // Linux: D3DCompile is vkd3d-shader (platform/linux/d3dcompile_vkd3d.cpp).
        compiler_identity=std::string("vkd3d-shader|")+vkd3d_shader_get_version(nullptr,nullptr);
        std::fprintf(stderr,"[SHADER CACHE] folder=%s verify=%d\n",folder.c_str(),int(verify));
        return;
#endif
        HMODULE module=GetModuleHandleA("d3dcompiler_47.dll");
        char path[MAX_PATH]{};WIN32_FILE_ATTRIBUTE_DATA data{};
        if(!module||!GetModuleFileNameA(module,path,MAX_PATH)||!GetFileAttributesExA(path,GetFileExInfoStandard,&data)){
            std::fprintf(stderr,"[SHADER CACHE] compiler identity unavailable; compiling\n");folder.clear();return;}
        char text[MAX_PATH+64];
        std::snprintf(text,sizeof text,"%s|%lu|%lu|%lu|%lu",path,data.nFileSizeHigh,data.nFileSizeLow,
            data.ftLastWriteTime.dwHighDateTime,data.ftLastWriteTime.dwLowDateTime);
        compiler_identity=text;
        std::fprintf(stderr,"[SHADER CACHE] folder=%s verify=%d\n",folder.c_str(),int(verify));
    }
    bool enabled() const {return !folder.empty();}
    static bool sha256(const void *data,size_t bytes,unsigned char out[32]) {
        return BCryptHash(BCRYPT_SHA256_ALG_HANDLE,nullptr,0,const_cast<PUCHAR>(static_cast<const unsigned char*>(data)),ULONG(bytes),out,32)>=0;
    }
    HRESULT compile(const void *source,size_t bytes,const char *name,const D3D_SHADER_MACRO *macros,
                    const char *entry,const char *profile,UINT flags,ID3DBlob **code,ID3DBlob **error) {
        if(folder.empty())return timed_compile(source,bytes,name,macros,entry,profile,flags,code,error);
        std::string key="punisher-shader-cache-v1|"+compiler_identity+'|'+entry+'|'+profile+'|'+std::to_string(flags)+'|';
        for(const D3D_SHADER_MACRO *m=macros;m&&m->Name;++m){key+=m->Name;key+='=';key+=m->Definition?m->Definition:"";key+=';';}
        key+='|';key.append(static_cast<const char*>(source),bytes);
        unsigned char digest[32];
        if(!sha256(key.data(),key.size(),digest))return timed_compile(source,bytes,name,macros,entry,profile,flags,code,error);
#ifdef _WIN32
        static const char *hex="0123456789abcdef";std::string file=folder+"\\";
#else
        static const char *hex="0123456789abcdef";std::string file=folder+"/";
#endif
        for(unsigned char c:digest){file+=hex[c>>4];file+=hex[c&15];}
        file+=".dxbc";
        std::vector<unsigned char> cached;
        if(read(file,cached)) {
            if(!verify){
                if(FAILED(D3DCreateBlob(cached.size(),code)))return E_OUTOFMEMORY;
                std::memcpy((*code)->GetBufferPointer(),cached.data(),cached.size());
                if(error)*error=nullptr;++hits;return S_OK;
            }
        }
        HRESULT hr=timed_compile(source,bytes,name,macros,entry,profile,flags,code,error);
        if(FAILED(hr))return hr;
        ++misses;
        const unsigned char *compiled=static_cast<const unsigned char*>((*code)->GetBufferPointer());
        const size_t size=(*code)->GetBufferSize();
        if(verify&&!cached.empty()) {
            if(cached.size()!=size||std::memcmp(cached.data(),compiled,size)){
                std::fprintf(stderr,"[STOP] shader cache mismatch: %s %s\n",name,entry);std::fflush(stderr);std::exit(92);}
            ++verified;return hr;
        }
        write(file,compiled,size);
        return hr;
    }
    void report() const {
        if(!folder.empty()||compile_ms>0)
            std::fprintf(stderr,"[SHADER CACHE] hits=%llu misses=%llu writes=%llu rejected=%llu verified=%llu compile_ms=%.1f\n",
                hits,misses,writes,rejected,verified,compile_ms);
    }
private:
    HRESULT timed_compile(const void *source,size_t bytes,const char *name,const D3D_SHADER_MACRO *macros,
                          const char *entry,const char *profile,UINT flags,ID3DBlob **code,ID3DBlob **error) {
        auto begin=std::chrono::steady_clock::now();
        HRESULT hr=D3DCompile(source,bytes,name,macros,nullptr,entry,profile,flags,0,code,error);
        compile_ms+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count();
        return hr;
    }
    // Bytecode followed by its SHA-256; anything else is rejected.
    bool read(const std::string &file,std::vector<unsigned char> &out) {
        FILE *f=std::fopen(file.c_str(),"rb");if(!f)return false;
        std::vector<unsigned char> data;unsigned char buffer[65536];size_t n;
        while((n=std::fread(buffer,1,sizeof buffer,f))>0)data.insert(data.end(),buffer,buffer+n);
        std::fclose(f);
        unsigned char digest[32];
        if(data.size()<=32||!sha256(data.data(),data.size()-32,digest)||std::memcmp(digest,data.data()+data.size()-32,32)){++rejected;return false;}
        data.resize(data.size()-32);out.swap(data);return true;
    }
    void write(const std::string &file,const unsigned char *data,size_t size) {
        unsigned char digest[32];if(!sha256(data,size,digest))return;
        std::string temporary=file+".tmp"+std::to_string(GetCurrentProcessId());
        FILE *f=std::fopen(temporary.c_str(),"wb");if(!f)return;
        bool ok=std::fwrite(data,1,size,f)==size&&std::fwrite(digest,1,32,f)==32;
        ok=std::fclose(f)==0&&ok;
        if(ok&&MoveFileExA(temporary.c_str(),file.c_str(),MOVEFILE_REPLACE_EXISTING))++writes;
        else DeleteFileA(temporary.c_str());
    }
};
