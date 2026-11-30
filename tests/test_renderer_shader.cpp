#include <windows.h>
#include <d3dcompiler.h>
#include <stdio.h>
int wmain(int argc,wchar_t **argv) {
    if(argc!=2)return 2;
    const char *entry[]={"vs_main","ps_main"};
    const char *target[]={"vs_5_0","ps_5_0"};
    for(int i=0;i<2;++i) {
        ID3DBlob *code=nullptr,*errors=nullptr;
        HRESULT hr=D3DCompileFromFile(argv[1],nullptr,D3D_COMPILE_STANDARD_FILE_INCLUDE,
            entry[i],target[i],D3DCOMPILE_OPTIMIZATION_LEVEL3|D3DCOMPILE_IEEE_STRICTNESS,0,&code,&errors);
        if(errors){fwrite(errors->GetBufferPointer(),1,errors->GetBufferSize(),stderr);errors->Release();}
        if(FAILED(hr)){printf("Shader %s failed %08X\n",entry[i],(unsigned)hr);return 1;}
        printf("Shader %s: %llu bytes\n",entry[i],(unsigned long long)code->GetBufferSize());
        code->Release();
    }
    return 0;
}
