/* Linux counterpart of src/runtime/cpu_interrupts.c: host serialization for
 * guest CLI/STI and maskable interrupt callbacks. Same semantics: a CLI'd
 * thread holds the (recursive, like CRITICAL_SECTION) interrupt lock until
 * STI; repeated CLI is idempotent; an interrupt runs only if it can take the
 * lock without waiting. Does not alter IRQL. */
#define _GNU_SOURCE
#include <pthread.h>
#include <stdint.h>
#include "recomp_types.h"

static __thread int masked;
static pthread_mutex_t interrupt_lock = PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;

void xbox_CpuSetInterruptFlag(int enabled)
{
    if (!enabled) {
        if (!masked) { pthread_mutex_lock(&interrupt_lock); masked = 1; }
        g_eflags &= ~0x200u;
    } else {
        g_eflags |= 0x200u;
        if (masked) { masked = 0; pthread_mutex_unlock(&interrupt_lock); }
    }
}

int xbox_CpuTryInterrupt(void)
{
    return !masked && pthread_mutex_trylock(&interrupt_lock) == 0;
}

void xbox_CpuEndInterrupt(void) { pthread_mutex_unlock(&interrupt_lock); }
