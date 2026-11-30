#pragma once
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include "../../third_party/renderdoc/renderdoc_app.h"

// Optional diagnostic capture only. Load before device creation; no linked DLL
// dependency, keyboard hooks, or default capture. One guest-flip interval uses
// the explicit D3D11 device because our renderer has no swap chain.
class RenderDocCapture {
    RENDERDOC_API_1_6_0 *api=nullptr;
    std::string trigger;
    bool active=false,finished=false;
public:
    bool initialize() {
        const char *dll=std::getenv("PUNISHER_RENDERDOC_DLL");
        if(!dll)return true;
        const char *output=std::getenv("PUNISHER_RENDERDOC_OUTPUT");
        const char *when=std::getenv("PUNISHER_RENDERDOC_TRIGGER");
        if(!output||!output[0]||!when||!when[0])return false;
        trigger=when;
        // Deliberately retain the module through process exit: device/context
        // objects and hooked entry points may still reference it at shutdown.
        HMODULE module=LoadLibraryExA(dll,nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
        if(!module)return false;
        auto get_api=reinterpret_cast<pRENDERDOC_GetAPI>(GetProcAddress(module,"RENDERDOC_GetAPI"));
        if(!get_api||get_api(eRENDERDOC_API_Version_1_6_0,reinterpret_cast<void**>(&api))!=1)return false;
        api->SetFocusToggleKeys(nullptr,0);api->SetCaptureKeys(nullptr,0);
        api->MaskOverlayBits(0,0);api->SetCaptureFilePathTemplate(output);
        int major,minor,patch;api->GetAPIVersion(&major,&minor,&patch);
        std::fprintf(stderr,"[RENDERDOC] ready API=%d.%d.%d\n",major,minor,patch);
        return true;
    }
    bool boundary(void *device) {
        if(!api||finished)return true;
        if(active) {
            bool okay=api->EndFrameCapture(device,nullptr)==1;
            active=false;finished=true;
            std::fprintf(stderr,"[RENDERDOC] complete=%u captures=%u\n",unsigned(okay),api->GetNumCaptures());
            return okay;
        }
        if(GetFileAttributesA(trigger.c_str())==INVALID_FILE_ATTRIBUTES)return true;
        if(api->IsFrameCapturing())return false;
        api->StartFrameCapture(device,nullptr);
        active=api->IsFrameCapturing()!=0;
        std::fprintf(stderr,"[RENDERDOC] started=%u\n",unsigned(active));
        return active;
    }
    void shutdown(void *device) {
        if(active){api->DiscardFrameCapture(device,nullptr);active=false;
            std::fputs("[RENDERDOC] incomplete capture discarded\n",stderr);}
    }
};
