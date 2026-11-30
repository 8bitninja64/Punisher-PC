/* Physical GP transfers; shared with the real allocator/APU regression fixture. */
#pragma once
#include "apu_shim.h"
#include <string.h>
#ifndef _WIN32
#include <sys/uio.h>
#include <unistd.h>
#endif
extern size_t g_xbox_total_ram,g_xbox_map_size;
static inline int punisher_gp_physical_copy(uint32_t address,void *buffer,size_t count,int write)
{
    size_t limit=g_xbox_map_size?g_xbox_map_size:g_xbox_total_ram;
    if(limit>0x10000000)limit=0x10000000;
    if(!g_apu_ram_ptr||address>=limit||count>limit-address)return 0;
    while(count) {
        size_t part=0x1000-(address&0xfff);if(part>count)part=count;
#ifdef PUNISHER_GP_PAGE_ONLY_CONTROL
        uint8_t *target=mcpx_apu_phys(address); /* retained failing control */
#else
        uint8_t *target=mcpx_apu_phys_span(address,&part);
        if(!part)return 0;
#endif
#ifdef _WIN32
        __try {
            if(write)memcpy(target,buffer,part);else memcpy(buffer,target,part);
        } __except(EXCEPTION_EXECUTE_HANDLER) {return 0;}
#else
        /* Fault-contained copy, as SEH above: the kernel reports EFAULT
         * instead of raising a signal on an unmapped or protected page. */
        {
            struct iovec mine={buffer,part},guest={target,part};
            ssize_t done=write?process_vm_writev(getpid(),&mine,1,&guest,1,0)
                              :process_vm_readv(getpid(),&mine,1,&guest,1,0);
            if(done!=(ssize_t)part)return 0;
        }
#endif
        address+=(uint32_t)part;buffer=(uint8_t *)buffer+part;count-=part;
    }
    return 1;
}
