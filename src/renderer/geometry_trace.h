#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "geometry_cache.h"

// Diagnostic signatures only. They never validate live resource contents.
// Capture one bounded submission sequence after a trigger, then analyze cache
// policies offline without another game launch. No proprietary vertices saved.
class GeometryTrace {
    std::string path,trigger;
    FILE *file=nullptr;
    BCRYPT_ALG_HANDLE algorithm=nullptr;
    unsigned polls=0,rows=0;
    bool finished=false;
    bool digest(const void *data,size_t bytes,char *hex) {
        unsigned char hash[32];
        if(BCryptHash(algorithm,nullptr,0,const_cast<PUCHAR>(static_cast<const unsigned char*>(data)),ULONG(bytes),hash,sizeof hash)<0)return false;
        const char *digits="0123456789abcdef";
        for(unsigned i=0;i<32;++i){hex[i*2]=digits[hash[i]>>4];hex[i*2+1]=digits[hash[i]&15];}
        hex[64]=0;return true;
    }
    bool finish() {
        if(!file)return true;
        int result=std::fclose(file);file=nullptr;finished=true;
        std::fprintf(stderr,"[GEOMETRY TRACE] rows=%u complete=%u\n",rows,unsigned(rows==4096&&result==0));
        return result==0;
    }
public:
    GeometryTrace() {
        if(const char *value=std::getenv("PUNISHER_GEOMETRY_TRACE"))path=value;
        if(const char *value=std::getenv("PUNISHER_GEOMETRY_TRIGGER"))trigger=value;
    }
    ~GeometryTrace(){finish();if(algorithm)BCryptCloseAlgorithmProvider(algorithm,0);}
    bool record(const void *vertices,size_t vertex_bytes,const void *indices,size_t index_bytes,UINT stride) {
        if(path.empty()||finished)return true;
        if(!file){
            if(!trigger.empty()&&((polls++%64)||GetFileAttributesA(trigger.c_str())==INVALID_FILE_ATTRIBUTES))return true;
            if(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return false;
            file=std::fopen(path.c_str(),"wx");if(!file)return false;
            std::setvbuf(file,nullptr,_IOFBF,64*1024);
            if(std::fprintf(file,"record,stride,vertex_bytes,index_bytes,legacy_key,wide_key,vertex_sha256,index_sha256\n")<0)return false;
        }
        char vertex_hash[65],index_hash[65];
        if(!digest(vertices,vertex_bytes,vertex_hash)||!digest(indices,index_bytes,index_hash))return false;
        auto old_key=GeometryCache::lookup_key(vertices,vertex_bytes,indices,index_bytes,stride);
        auto wide_key=GeometryCache::lookup_key(vertices,vertex_bytes,indices,index_bytes,stride,true);
        if(std::fprintf(file,"%u,%u,%zu,%zu,%016llx,%016llx,%s,%s\n",rows,stride,vertex_bytes,index_bytes,old_key,wide_key,vertex_hash,index_hash)<0)return false;
        return ++rows<4096||finish();
    }
};
