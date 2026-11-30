#include <windows.h>
#include <stdint.h>
#include "recomp_types.h"
__declspec(thread) uint32_t g_eflags = 0x202;
__declspec(thread) int g_df;
extern void xbox_CpuSetInterruptFlag(int);
extern int xbox_CpuTryInterrupt(void);
extern void xbox_CpuEndInterrupt(void);
static DWORD WINAPI attempt(LPVOID ignored) {
    (void)ignored;
    int acquired = xbox_CpuTryInterrupt();
    if (acquired) xbox_CpuEndInterrupt();
    return acquired;
}
static DWORD remote_attempt(void) {
    DWORD result = 99;
    HANDLE worker = CreateThread(NULL, 0, attempt, NULL, 0, NULL);
    if (!worker) return 99;
    if (WaitForSingleObject(worker, 1000) == WAIT_OBJECT_0)
        GetExitCodeThread(worker, &result);
    CloseHandle(worker);
    return result;
}
int main(void) {
    if (remote_attempt() != 1) return 1;
    xbox_CpuSetInterruptFlag(0);
    xbox_CpuSetInterruptFlag(0);
    if ((g_eflags & 0x200) || xbox_CpuTryInterrupt() || remote_attempt()) return 2;
    xbox_CpuSetInterruptFlag(1);
    if (!(g_eflags & 0x200) || remote_attempt() != 1) return 3;
    xbox_CpuSetInterruptFlag(1);
    if (remote_attempt() != 1 || (g_eflags & ~0x200u) != 2) return 4;
    recomp_popfd(0x403u);
    if (remote_attempt() || recomp_pushfd() != 0x403u || !g_df) return 5;
    recomp_popfd(0x203u);
    if (remote_attempt() != 1 || recomp_pushfd() != 0x203u || g_df) return 6;
    return 0;
}
