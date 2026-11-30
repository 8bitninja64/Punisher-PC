// Controlled inputs for privately supplied Xbox vertex-program definitions.
// The corpus is an interpreter oracle, not a capture of original hardware.
extern "C" {
#include "nv2a_vsh_interp.h"
}
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>
#include <cstring>
#include <cmath>
#include <stdexcept>
#include <cstdio>
namespace fs=std::filesystem;
struct Record {
    uint32_t magic=0x56534332,start=0,context=0,count=0;
    uint32_t program[136][4]{};
    float constants[192][4]{},input[16][4]{};
    Nv2aVshOutput expected{};
};
static_assert(sizeof(Record)==5648);
struct Program {fs::path path;std::vector<uint32_t> words;};
int main(int argc,char **argv) try {
    if(argc<3){std::cerr<<"vertex_asset_corpus NEW_OUTPUT_DIR FILE.xvu...\n";return 2;}
    fs::path output=argv[1];
    if(fs::exists(output))throw std::runtime_error("Refusing to overwrite output directory");
    std::vector<Program> programs;
    // Validate every input before creating output; never silently truncate,
    // change terminators, accept state programs or repair an invalid header.
    for(int i=2;i<argc;++i){
        fs::path path=argv[i];auto size=fs::file_size(path);
        if(size<20||size>4+136*16||size%16!=4)throw std::runtime_error("Invalid vertex asset size");
        std::ifstream f(path,std::ios::binary);uint32_t header=0;f.read(reinterpret_cast<char*>(&header),4);
        unsigned count=header>>16;
        if((header&65535)!=0x2078||!count||count>136||size!=4+count*16)
            throw std::runtime_error("Invalid vertex asset header");
        Program p{path,std::vector<uint32_t>(count*4)};
        f.read(reinterpret_cast<char*>(p.words.data()),count*16);
        if(!f)throw std::runtime_error("Truncated vertex asset");
        for(unsigned n=0;n<count;++n)if(bool(p.words[n*4+3]&1)!=(n==count-1))
            throw std::runtime_error("Invalid vertex asset terminator");
        programs.push_back(std::move(p));
    }
    if(!fs::create_directory(output))throw std::runtime_error("Cannot create new corpus directory");
    std::ofstream index(output/"index.csv");index<<"record,program,case,nonfinite_components\n";
    uint32_t seed=0x36D19AB7;auto next=[&](){seed=seed*1664525u+1013904223u;return seed;};
    auto unit=[&](){return float((next()>>8)&65535)/65535;};
    unsigned total=0,nonfinite=0;
    for(const auto &p:programs){
        Record r{};r.count=unsigned(p.words.size()/4);std::memcpy(r.program,p.words.data(),p.words.size()*4);
        nv2a_vsh_set_load_slot(0);for(auto &instruction:r.program)for(auto word:instruction)nv2a_vsh_program_word(word);
        nv2a_vsh_set_start_slot(0);nv2a_vsh_set_cxt_write(0);
        for(unsigned variant=0;variant<64;++variant){
            for(auto &c:r.constants)for(float &v:c)v=unit()*2-1;
            for(auto &a:r.input)for(float &v:a)v=unit();
            r.input[0][0]=unit()*2-1;r.input[0][1]=unit()*2-1;r.input[0][3]=1;
            // Include signed inputs as well as ordinary positive attributes.
            if(variant&1)for(unsigned a=1;a<16;++a)for(float &v:r.input[a])v=v*2-1;
            for(unsigned c=0;c<4;++c){r.constants[58][c]=1;r.constants[59][c]=0;}
            for(unsigned c=0;c<192;++c)nv2a_vsh_set_constant(c,r.constants[c]);
            if(!nv2a_vsh_run(r.input,&r.expected))throw std::runtime_error("CPU refused vertex program");
            unsigned invalid=0;const float *values=reinterpret_cast<const float*>(&r.expected);
            for(unsigned c=0;c<32;++c)invalid+=!std::isfinite(values[c]);nonfinite+=invalid;
            char name[40];std::snprintf(name,sizeof name,"vertex%04u.bin",total++);
            std::ofstream file(output/name,std::ios::binary);file.write(reinterpret_cast<const char*>(&r),sizeof r);
            if(!file)throw std::runtime_error("Corpus write failed");
            index<<name<<','<<p.path.filename().string()<<','<<variant<<','<<invalid<<'\n';
        }
    }
    if(!index)throw std::runtime_error("Corpus index write failed");
    std::cout<<"programs="<<programs.size()<<" records="<<total<<" nonfinite_components="<<nonfinite
             <<"; controlled inputs, CPU oracle, no original-hardware claim\n";
    return 0;
} catch(const std::exception &e){std::cerr<<e.what()<<'\n';return 2;}
