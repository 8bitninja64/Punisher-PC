/* Host serialization for guest CLI/STI and maskable interrupt callbacks.
 * Does not alter IRQL. Repeated CLI is idempotent, as on x86.
 */
#include <windows.h>
#include <stdint.h>
#ifdef RECOMP_REGS_IN_MODULE  /* the register lives in the game module */
#include "kernel/recomp_module_regs.h"
#else
extern __declspec(thread) uint32_t g_eflags;
#endif
static __declspec(thread) int masked;
static INIT_ONCE once = INIT_ONCE_STATIC_INIT;
static CRITICAL_SECTION interrupt_lock;
static BOOL CALLBACK initialize(PINIT_ONCE o, PVOID p, PVOID *c) {
    (void)o; (void)p; (void)c;
    InitializeCriticalSection(&interrupt_lock);
    return TRUE;
}
void xbox_CpuSetInterruptFlag(int enabled) {
    InitOnceExecuteOnce(&once, initialize, NULL, NULL);
    if (!enabled) {
        if (!masked) { EnterCriticalSection(&interrupt_lock); masked = 1; }
        g_eflags &= ~0x200u;
    } else {
        g_eflags |= 0x200u;
        if (masked) { masked = 0; LeaveCriticalSection(&interrupt_lock); }
    }
}
int xbox_CpuTryInterrupt(void) {
    InitOnceExecuteOnce(&once, initialize, NULL, NULL);
    return !masked && TryEnterCriticalSection(&interrupt_lock);
}
void xbox_CpuEndInterrupt(void) { LeaveCriticalSection(&interrupt_lock); }
