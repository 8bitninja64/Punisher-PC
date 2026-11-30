#pragma once
/* Linux: the access-fault record the host's SIGSEGV handler hands to the
 * renderer's vectored handlers. Same layout as Windows' EXCEPTION_RECORD and
 * EXCEPTION_POINTERS (x86-64), in plain C types so the renderer (DXVK headers)
 * and the host (framework headers) agree on it. */
#include <stdint.h>
typedef struct PunisherFaultRecord {
    uint32_t ExceptionCode;
    uint32_t ExceptionFlags;
    struct PunisherFaultRecord *ExceptionRecord;
    void *ExceptionAddress;
    uint32_t NumberParameters;
    uintptr_t ExceptionInformation[15];
} PunisherFaultRecord;
typedef struct PunisherFaultPointers {
    PunisherFaultRecord *ExceptionRecord;
    void *ContextRecord;
} PunisherFaultPointers;
typedef int32_t (*PunisherFaultHandler)(PunisherFaultPointers *info);
#ifdef __cplusplus
extern "C" {
#endif
/* Registers a handler (AddVectoredExceptionHandler on Linux). */
void *punisher_add_fault_handler(uint32_t first, PunisherFaultHandler handler);
/* The host's SIGSEGV handler: 1 when a handler resolved the fault (retry the
 * access), 0 to continue with the host's own handling. */
int punisher_linux_offer_fault(void *address, int write);
#ifdef __cplusplus
}
#endif
