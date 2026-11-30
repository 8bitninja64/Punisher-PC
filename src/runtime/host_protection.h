#ifndef PUNISHER_HOST_PROTECTION_H
#define PUNISHER_HOST_PROTECTION_H
#include <stdlib.h>
#include <stddef.h>

/* Callers supply the platform's Win32-compatible types/functions. The existing
 * fallback permanently retires pages. Experimental leases bracket synchronous
 * metadata/protection calls; they never promise that a pending operation ended.
 * The renderer rechecks both aliases' actual protections before any later arm. */
#ifdef __cplusplus
extern "C" {
#endif
void xbox_ContiguousHostAccess(void *,size_t);
void xbox_ContiguousHostIo(void *,size_t,int);
#ifdef __cplusplus
}
#endif
static int punisher_protection_leases(void) {
    /* Environment configuration is immutable after startup. */
    return getenv("PUNISHER_PROTECTION_LEASES")!=NULL;
}
static SIZE_T punisher_host_query(void *address,MEMORY_BASIC_INFORMATION *info) {
    int lease=punisher_protection_leases();SIZE_T result;DWORD error;
    if(lease)xbox_ContiguousHostIo(address,1,1);else xbox_ContiguousHostAccess(address,1);
    result=VirtualQuery(address,info,sizeof *info);error=GetLastError();
    if(lease)xbox_ContiguousHostIo(address,1,0);
    SetLastError(error);return result;
}
static BOOL punisher_host_protect(void *address,size_t bytes,DWORD protect,DWORD *old) {
    int lease=punisher_protection_leases();BOOL result;DWORD error;
    if(lease)xbox_ContiguousHostIo(address,bytes,1);else xbox_ContiguousHostAccess(address,bytes);
    result=VirtualProtect(address,bytes,protect,old);error=GetLastError();
    if(lease)xbox_ContiguousHostIo(address,bytes,0);
    SetLastError(error);return result;
}
#endif
