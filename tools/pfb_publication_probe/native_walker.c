#include <stdio.h>
#include <stdlib.h>
static int permission,registered;
static void final_check(void){if(permission){fprintf(stderr,"permission leaked past walk\n");_Exit(4);}}
void punisher_pfb_service_scope(int open){
    if(!registered){if(atexit(final_check))abort();registered=1;}
    if(open==permission){fprintf(stderr,"unbalanced permission\n");abort();}
    permission=open;
}
#include PFB_NATIVE_SCANNER
