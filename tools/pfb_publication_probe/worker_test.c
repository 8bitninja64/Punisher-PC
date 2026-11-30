#include <windows.h>
static HANDLE expired_event;
#define PFB_WORKER_EXPIRED() SetEvent(expired_event)
#include "worker.h"
static volatile LONG word;
static unsigned checks,failures;
#define CHECK(x) do{++checks;if(!(x)){++failures;printf("FAIL %d %s\n",__LINE__,#x);}}while(0)
static int wait_clear(void){for(unsigned i=0;i<200;++i){if(!(InterlockedCompareExchange(&word,0,0)&0x10000))return 1;Sleep(1);}return 0;}
int main(void){
    expired_event=CreateEvent(NULL,FALSE,FALSE,NULL);CHECK(expired_event!=NULL);
    punisher_pfb_service_request();punisher_pfb_service_scope(1);
    for(unsigned i=0;i<16;++i){
        word=0x10080;pfb_service_start(&word);
        punisher_pfb_service_request();CHECK(WaitForSingleObject(expired_event,2000)==WAIT_OBJECT_0);CHECK(word==0x10080);
        punisher_pfb_service_scope(1);punisher_pfb_service_request();CHECK(wait_clear());CHECK(word==0x80);
        /* Wake with no request; after the bounded window a late store must
         * remain pending until the normal owner or a new wake handles it. */
        punisher_pfb_service_request();CHECK(WaitForSingleObject(expired_event,2000)==WAIT_OBJECT_0);
        punisher_pfb_service_scope(0);InterlockedOr(&word,0x10000);
        punisher_pfb_service_request();CHECK(WaitForSingleObject(expired_event,2000)==WAIT_OBJECT_0);CHECK(word==0x10080);
        pfb_service_stop();CHECK(word==0x10080);CHECK(pfb_request_word==NULL);
        punisher_pfb_service_request();punisher_pfb_service_scope(1);
    }
    CloseHandle(expired_event);
    printf("{\"checks\":%u,\"failures\":%u,\"lifecycles\":16}\n",checks,failures);
    return failures?1:0;
}
