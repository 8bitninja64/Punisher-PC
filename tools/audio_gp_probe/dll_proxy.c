/* Offline MSVC caller boundary for the separately compiled GP backend. */
#include "audio_gp_transport.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
static HMODULE module;
static const PunisherGpApi *api;
static void initialize(void){
    if(api)return;
    const char *path=getenv("PUNISHER_GP_DLL");if(!path||!*path)abort();
    module=LoadLibraryExA(path,NULL,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if(!module){fprintf(stderr,"Cannot load GP DLL: %lu\n",GetLastError());abort();}
    typedef const PunisherGpApi *(*GetApi)(void);
    GetApi get=(GetApi)GetProcAddress(module,"punisher_gp_get_api");if(!get)abort();api=get();
    if(!api||api->version!=1||api->size!=sizeof(*api))abort();
    fprintf(stderr,"MSVC caller loaded %s GP backend\n",api->name);
}
PunisherGp *punisher_gp_create(PunisherGpBus bus){initialize();return api->create(bus);}
void punisher_gp_destroy(PunisherGp *gp){api->destroy(gp);FreeLibrary(module);module=NULL;api=NULL;}
int punisher_gp_read(PunisherGp *gp,uint32_t offset,uint32_t *value){return api->read(gp,offset,value);}
int punisher_gp_write(PunisherGp *gp,uint32_t offset,uint32_t value){return api->write(gp,offset,value);}
int punisher_gp_frame(PunisherGp *gp,const int32_t *input,int32_t *output,uint32_t budget){return api->frame(gp,input,output,budget);}
unsigned punisher_gp_fault(const PunisherGp *gp){return api->fault(gp);}
uint32_t punisher_gp_cycles(const PunisherGp *gp){return api->cycles(gp);}
